/*
 * Copyright (c) 2009-2010 Stephen Williams (steve@icarus.com)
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

# include  "permaheap.h"
# include  <cstdlib>
# include  <new>
#if defined(__linux__)
# include  <sys/mman.h>
#endif
# include  <cassert>

void* permaheap_chunk(size_t size)
{
      void*res = 0;
#if defined(__linux__)
      if (posix_memalign(&res, size, size) != 0) throw std::bad_alloc();
# if defined(MADV_HUGEPAGE)
      madvise(res, size, MADV_HUGEPAGE);
# endif
#else
      res = ::new char[size];
#endif
      return res;
}

permaheap::permaheap()
{
      chunk_ptr_ = initial_chunk_.bytes;
      chunk_remaining_ = sizeof(initial_chunk_);
      heap_total_ = chunk_remaining_;
}

permaheap::~permaheap()
{
}

void* permaheap::alloc(size_t size)
{
      assert(size <= CHUNK_SIZE);

      if (size > chunk_remaining_) {
	    chunk_ptr_ = static_cast<char*>(permaheap_chunk(CHUNK_SIZE));
	    chunk_remaining_ = CHUNK_SIZE;
	    heap_total_ += CHUNK_SIZE;
      }

      assert( (size%sizeof(void*)) == 0 );

      void*res = chunk_ptr_;
      chunk_ptr_ += size;
      chunk_remaining_ -= size;

      return res;
}
