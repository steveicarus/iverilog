/*
 * Copyright (c) 2001-2013 Stephen Williams (steve@icarus.com)
 *
 *    This source code is free software; you can redistribute it
 *    and/or modify it in source code form under the terms of the GNU
 *    General Public License as published by the Free Software
 *    Foundation; either version 2 of the License, or (at your option)
 *    any later version.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program; if not, write to the Free Software
 *    Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA.
 */

# include  "symbols.h"
# include  <cstdint>
# include  <cstring>
# include  <cassert>

using namespace std;

/*
 * The keys of the symbol table are null terminated strings. Keep them
 * in a string buffer, with the strings separated by a single null,
 * for compact use of memory. This also makes it easy to delete the
 * entire lot of keys, simply by deleting the heaps.
 *
 * The key_strdup() function below allocates the strings from this
 * buffer, possibly making a new buffer if needed.
 */
struct key_strings {
      struct key_strings*next;
      char data[64*1024 - sizeof(struct key_strings*)];
};

char*symbol_table_s::key_strdup_(const char*str)
{
      unsigned len = strlen(str);
      assert( (len+1) <= sizeof str_chunk->data );

      if ( (len+1) > (sizeof str_chunk->data - str_used) ) {
	    key_strings*tmp = new key_strings;
	    tmp->next = str_chunk;
	    str_chunk = tmp;
	    str_used = 0;
      }

      char*res = str_chunk->data + str_used;
      str_used += len + 1;
      strcpy(res, str);
      return res;
}

/*
 * The table is an open addressing hash table. Its size is a power of two, and
 * it is never more than half full.
 */
static const size_t INITIAL_SIZE = 256;

/* This is the 64bit FNV-1a hash. The labels differ mostly in the last few
   characters, so also bring the high bits down to where the index is taken. */
static inline size_t hash_key(const char*key)
{
      uint64_t hash = UINT64_C(14695981039346656037);
      for ( ; *key ; key += 1)
	    hash = (hash ^ static_cast<unsigned char>(*key)) * UINT64_C(1099511628211);
      return static_cast<size_t>(hash ^ (hash >> 32));
}

symbol_table_s::symbol_table_s()
: table_(INITIAL_SIZE, symbol_entry_s()), count_(0)
{
      str_chunk = new key_strings;
      str_chunk->next = 0;
      str_used = 0;
}

void symbol_table_s::grow_()
{
      vector<symbol_entry_s> old (2*table_.size(), symbol_entry_s());
      old.swap(table_);

      const size_t mask = table_.size() - 1;
      for (const symbol_entry_s&cur : old) {
	    if (cur.key == 0) continue;
	    size_t idx = cur.hash & mask;
	    while (table_[idx].key)
		  idx = (idx + 1) & mask;
	    table_[idx] = cur;
      }
}

/*
 * Find the entry for the key. If there is none, then make one with the value
 * zero.
 */
symbol_entry_s& symbol_table_s::find_entry_(const char*key)
{
      const size_t hash = hash_key(key);
      size_t mask = table_.size() - 1;
      size_t idx = hash & mask;
      while (table_[idx].key) {
	    if (table_[idx].hash == hash && strcmp(table_[idx].key, key) == 0)
		  return table_[idx];
	    idx = (idx + 1) & mask;
      }

      if (2*(count_ + 1) > table_.size()) {
	    grow_();
	    mask = table_.size() - 1;
	    idx = hash & mask;
	    while (table_[idx].key)
		  idx = (idx + 1) & mask;
      }

      count_ += 1;
      table_[idx].key = key_strdup_(key);
      table_[idx].hash = hash;
      return table_[idx];
}

void symbol_table_s::sym_set_value(const char*key, symbol_value_t val)
{
      find_entry_(key).val = val;
}

symbol_value_t symbol_table_s::sym_get_value(const char*key)
{
      return find_entry_(key).val;
}

symbol_table_s::~symbol_table_s()
{
      while (str_chunk) {
	    key_strings*tmp = str_chunk;
	    str_chunk = tmp->next;
	    delete tmp;
      }
}
