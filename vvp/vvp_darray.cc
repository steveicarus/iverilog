/*
 * Copyright (c) 2012-2025 Stephen Williams (steve@icarus.com)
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

# include  "vvp_darray.h"
# include  <algorithm>
# include  <cassert>
# include  <cstdio>
# include  <cstdlib>
# include  <cstring>
# include  <functional>
# include  <iostream>
# include  <numeric>
# include  <random>
# include  <typeinfo>

using namespace std;

namespace {

static std::mt19937& shuffle_rng(void)
{
      static std::mt19937 rng(std::random_device{}());
      return rng;
}

static bool vec4_lt_unsigned(const vvp_vector4_t&a, const vvp_vector4_t&b)
{
      if (a.eeq(b)) return false;
      vvp_bit4_t gt = compare_gtge(b, a, BIT4_1);
      if (gt == BIT4_X) return false;
      return gt == BIT4_1;
}

static bool vec4_lt_signed(const vvp_vector4_t&a, const vvp_vector4_t&b)
{
      if (a.eeq(b)) return false;
      vvp_bit4_t gt = compare_gtge_signed(b, a, BIT4_1);
      if (gt == BIT4_X) return false;
      return gt == BIT4_1;
}

template <class T> static void reorder_values(vvp_darray&values,
					      std::vector<unsigned> order)
{
      for (unsigned i = 0; i < order.size(); ++i) {
	    if (order[i] == i) continue;
	    T first, value;
	    values.get_word(i, first);
	    unsigned dst = i;
	    while (order[dst] != i) {
		  unsigned src = order[dst];
		  values.get_word(src, value);
		  values.set_word(dst, value);
		  order[dst] = dst;
		  dst = src;
	    }
	    values.set_word(dst, first);
	    order[dst] = dst;
      }
}

static void apply_sort_order(vvp_darray&values, std::vector<unsigned> order)
{
      if (dynamic_cast<vvp_queue_real*>(&values) ||
	  dynamic_cast<vvp_darray_real*>(&values))
	    reorder_values<double>(values, std::move(order));
      else if (dynamic_cast<vvp_queue_string*>(&values) ||
	       dynamic_cast<vvp_darray_string*>(&values))
	    reorder_values<std::string>(values, std::move(order));
      else
	    reorder_values<vvp_vector4_t>(values, std::move(order));
}

} // namespace

vvp_darray::~vvp_darray()
{
}

void vvp_darray::reverse_elems(void)
{
      cerr << "XXXX reverse_elems() not implemented for "
           << typeid(*this).name() << endl;
}

void vvp_darray::sort_elems(bool /*ascending*/)
{
      cerr << "XXXX sort_elems() not implemented for "
           << typeid(*this).name() << endl;
}

void vvp_darray::sort_elems_signed(bool ascending)
{
      sort_elems(ascending);
}

void vvp_darray::shuffle_elems(void)
{
      cerr << "XXXX shuffle_elems() not implemented for "
           << typeid(*this).name() << endl;
}

vvp_darray* vvp_darray::create(const char*type, size_t size)
{
      if (strcmp(type, "b8") == 0) return new vvp_darray_atom<uint8_t>(size);
      if (strcmp(type, "b16") == 0) return new vvp_darray_atom<uint16_t>(size);
      if (strcmp(type, "b32") == 0) return new vvp_darray_atom<uint32_t>(size);
      if (strcmp(type, "b64") == 0) return new vvp_darray_atom<uint64_t>(size);
      if (strcmp(type, "sb8") == 0) return new vvp_darray_atom<int8_t>(size);
      if (strcmp(type, "sb16") == 0) return new vvp_darray_atom<int16_t>(size);
      if (strcmp(type, "sb32") == 0) return new vvp_darray_atom<int32_t>(size);
      if (strcmp(type, "sb64") == 0) return new vvp_darray_atom<int64_t>(size);
      if (strcmp(type, "r") == 0) return new vvp_darray_real(size);
      if (strcmp(type, "S") == 0) return new vvp_darray_string(size);
      if (strcmp(type, "o") == 0) return new vvp_darray_object(size);

	// The rest are vectors: b<wid> is 2-state, v<wid> or L<wid> (in a
	// class) is 4-state, and the sign makes no difference here.
      const char*cp = type[0] == 's' ? type+1 : type;
      unsigned wid;
      int n = 0;
      if (cp[0] == 0 || sscanf(cp+1, "%u%n", &wid, &n) != 1 || cp[n+1] != 0)
	    return nullptr;

      switch (cp[0]) {
	  case 'b':
	    return new vvp_darray_vec2(size, wid);
	  case 'v':
	  case 'L':
	    return new vvp_darray_vec4(size, wid);
	  default:
	    return nullptr;
      }
}

void vvp_darray::set_word(unsigned, const vvp_vector4_t&)
{
      cerr << "XXXX set_word(vvp_vector4_t) not implemented for " << typeid(*this).name() << endl;
}

void vvp_darray::set_word(unsigned, double)
{
      cerr << "XXXX set_word(double) not implemented for " << typeid(*this).name() << endl;
}

void vvp_darray::set_word(unsigned, const string&)
{
      cerr << "XXXX set_word(string) not implemented for " << typeid(*this).name() << endl;
}

void vvp_darray::set_word(unsigned, const vvp_object_t&)
{
      cerr << "XXXX set_word(vvp_object_t) not implemented for " << typeid(*this).name() << endl;
}

void vvp_darray::get_word(unsigned, vvp_vector4_t&)
{
      cerr << "XXXX get_word(vvp_vector4_t) not implemented for " << typeid(*this).name() << endl;
}

void vvp_darray::get_word(unsigned, double&)
{
      cerr << "XXXX get_word(double) not implemented for " << typeid(*this).name() << endl;
}

void vvp_darray::get_word(unsigned, string&)
{
      cerr << "XXXX get_word(string) not implemented for " << typeid(*this).name() << endl;
}

void vvp_darray::get_word(unsigned, vvp_object_t&)
{
      cerr << "XXXX get_word(vvp_object_t) not implemented for " << typeid(*this).name() << endl;
}

vvp_vector4_t vvp_darray::get_bitstream(bool)
{
      cerr << "XXXX get_bitstream() not implemented for " << typeid(*this).name() << endl;
      return vvp_vector4_t();
}

template <class TYPE> vvp_darray_atom<TYPE>::~vvp_darray_atom()
{
}

template <class TYPE> size_t vvp_darray_atom<TYPE>::get_size() const
{
      return array_.size();
}

template <class TYPE> void vvp_darray_atom<TYPE>::reverse_elems(void)
{
      size_t n = array_.size();
      for (size_t idx = 0 ; idx < n/2 ; idx += 1) {
	    std::swap(array_[idx], array_[n-1-idx]);
      }
}

template <class TYPE> void vvp_darray_atom<TYPE>::sort_elems(bool ascending)
{
      if (ascending) std::sort(array_.begin(), array_.end());
      else std::sort(array_.begin(), array_.end(), std::greater<TYPE>());
}

template <class TYPE> void vvp_darray_atom<TYPE>::shuffle_elems(void)
{
      std::shuffle(array_.begin(), array_.end(), shuffle_rng());
}

template <class TYPE> void vvp_darray_atom<TYPE>::set_word(unsigned adr, const vvp_vector4_t&value)
{
      if (adr >= array_.size())
	    return;
      TYPE tmp;
      vector4_to_value(value, tmp, true, false);
      array_[adr] = tmp;
}

template <class TYPE> void vvp_darray_atom<TYPE>::get_word(unsigned adr, vvp_vector4_t&value)
{
      if (adr >= array_.size()) {
	    value = vvp_vector4_t(8*sizeof(TYPE), BIT4_X);
	    return;
      }

      TYPE word = array_[adr];
      vvp_vector4_t tmp (8*sizeof(TYPE), BIT4_0);
      for (unsigned idx = 0 ; idx < tmp.size() ; idx += 1) {
	    if (word&1) tmp.set_bit(idx, BIT4_1);
	    word >>= 1;
      }
      value = tmp;
}

template <class TYPE> void vvp_darray_atom<TYPE>::shallow_copy(const vvp_object*obj)
{
      const vvp_darray_atom<TYPE>*that = dynamic_cast<const vvp_darray_atom<TYPE>*>(obj);
      assert(that);

      unsigned num_items = min(array_.size(), that->array_.size());
      for (unsigned idx = 0 ; idx < num_items ; idx += 1)
	    array_[idx] = that->array_[idx];
}

template <class TYPE> vvp_object* vvp_darray_atom<TYPE>::duplicate(void) const
{
      vvp_darray_atom<TYPE>*that = new vvp_darray_atom<TYPE>(array_.size());
      for (size_t idx = 0 ; idx < array_.size() ; idx += 1)
	    that->array_[idx] = array_[idx];

      return that;
}

template <class TYPE> vvp_vector4_t vvp_darray_atom<TYPE>::get_bitstream(bool)
{
      const unsigned word_wid = sizeof(TYPE) * 8;

      vvp_vector4_t vec(array_.size() * word_wid, BIT4_0);

      unsigned adx = 0;
      unsigned vdx = vec.size();
      while (vdx > 0) {
            TYPE word = array_[adx++];
            vdx -= word_wid;
            for (unsigned bdx = 0; bdx < word_wid; bdx += 1) {
                  if (word & 1)
                        vec.set_bit(vdx+bdx, BIT4_1);
                  word >>= 1;
            }
      }

      return vec;
}

template class vvp_darray_atom<uint8_t>;
template class vvp_darray_atom<uint16_t>;
template class vvp_darray_atom<uint32_t>;
template class vvp_darray_atom<uint64_t>;
template class vvp_darray_atom<int8_t>;
template class vvp_darray_atom<int16_t>;
template class vvp_darray_atom<int32_t>;
template class vvp_darray_atom<int64_t>;

vvp_darray_vec4::~vvp_darray_vec4()
{
}

size_t vvp_darray_vec4::get_size(void) const
{
      return array_.size();
}

void vvp_darray_vec4::set_word(unsigned adr, const vvp_vector4_t&value)
{
      if (adr >= array_.size()) return;
      assert(value.size() == word_wid_);
      array_[adr] = value;
}

void vvp_darray_vec4::get_word(unsigned adr, vvp_vector4_t&value)
{
	/*
	 * Return an undefined value for an out of range address or if the
	 * value has not been written yet (has a size of zero).
	 */
      if ((adr >= array_.size()) || (array_[adr].size() == 0)) {
	    value = vvp_vector4_t(word_wid_, BIT4_X);
	    return;
      }
      value = array_[adr];
      assert(value.size() == word_wid_);
}

void vvp_darray_vec4::shallow_copy(const vvp_object*obj)
{
      const vvp_darray_vec4*that = dynamic_cast<const vvp_darray_vec4*>(obj);
      assert(that);

      unsigned num_items = min(array_.size(), that->array_.size());
      for (unsigned idx = 0 ; idx < num_items ; idx += 1)
	    array_[idx] = that->array_[idx];
}

vvp_object* vvp_darray_vec4::duplicate(void) const
{
      vvp_darray_vec4*that = new vvp_darray_vec4(array_.size(), word_wid_);

      for (size_t idx = 0 ; idx < array_.size() ; idx += 1)
	    that->array_[idx] = array_[idx];

      return that;
}

vvp_vector4_t vvp_darray_vec4::get_bitstream(bool as_vec4)
{
      vvp_vector4_t vec(array_.size() * word_wid_, BIT4_0);

      unsigned adx = 0;
      unsigned vdx = vec.size();
      while (vdx > 0) {
            vdx -= word_wid_;
            for (unsigned bdx = 0; bdx < word_wid_; bdx += 1) {
                  vvp_bit4_t bit = array_[adx].value(bdx);
                  if (as_vec4 || (bit == BIT4_1))
                        vec.set_bit(vdx+bdx, bit);
            }
            adx++;
      }

      return vec;
}

void vvp_darray_vec4::reverse_elems(void)
{
      size_t n = array_.size();
      for (size_t idx = 0 ; idx < n/2 ; idx += 1) {
	    std::swap(array_[idx], array_[n-1-idx]);
      }
}

void vvp_darray_vec4::sort_elems(bool ascending)
{
      if (ascending) {
	    std::sort(array_.begin(), array_.end(), vec4_lt_unsigned);
      } else {
	    std::sort(array_.begin(), array_.end(),
		      [](const vvp_vector4_t&a, const vvp_vector4_t&b) {
			    return vec4_lt_unsigned(b, a);
		      });
      }
}

void vvp_darray_vec4::sort_elems_signed(bool ascending)
{
      if (ascending) {
	    std::sort(array_.begin(), array_.end(), vec4_lt_signed);
      } else {
	    std::sort(array_.begin(), array_.end(),
		      [](const vvp_vector4_t&a, const vvp_vector4_t&b) {
			    return vec4_lt_signed(b, a);
		      });
      }
}

void vvp_darray_vec4::shuffle_elems(void)
{
      std::shuffle(array_.begin(), array_.end(), shuffle_rng());
}

void vvp_darray_vec2::reverse_elems(void)
{
      size_t n = array_.size();
      for (size_t idx = 0 ; idx < n/2 ; idx += 1) {
	    std::swap(array_[idx], array_[n-1-idx]);
      }
}

void vvp_darray_vec2::sort_elems(bool ascending)
{
      if (ascending) {
	    std::sort(array_.begin(), array_.end());
      } else {
	    std::sort(array_.begin(), array_.end(),
		      [](const vvp_vector2_t&a, const vvp_vector2_t&b) {
			    return b < a;
		      });
      }
}

void vvp_darray_vec2::shuffle_elems(void)
{
      std::shuffle(array_.begin(), array_.end(), shuffle_rng());
}

vvp_darray_vec2::~vvp_darray_vec2()
{
}

size_t vvp_darray_vec2::get_size(void) const
{
      return array_.size();
}

void vvp_darray_vec2::set_word(unsigned adr, const vvp_vector4_t&value)
{
      if (adr >= array_.size()) return;
      assert(value.size() == word_wid_);
      array_[adr] = value;
}

void vvp_darray_vec2::get_word(unsigned adr, vvp_vector4_t&value)
{
	/*
	 * Return a zero value for an out of range address or if the
	 * value has not been written yet (has a size of zero).
	 */
      if ((adr >= array_.size()) || (array_[adr].size() == 0)) {
	    value = vvp_vector4_t(word_wid_, BIT4_0);
	    return;
      }
      assert(array_[adr].size() == word_wid_);
      value.resize(word_wid_);
      for (unsigned idx = 0; idx < word_wid_; idx += 1) {
	    value.set_bit(idx, array_[adr].value4(idx));
      }
}

void vvp_darray_vec2::shallow_copy(const vvp_object*obj)
{
      const vvp_darray_vec2*that = dynamic_cast<const vvp_darray_vec2*>(obj);
      assert(that);

      unsigned num_items = min(array_.size(), that->array_.size());
      for (unsigned idx = 0 ; idx < num_items ; idx += 1)
	    array_[idx] = that->array_[idx];
}

vvp_object* vvp_darray_vec2::duplicate(void) const
{
      vvp_darray_vec2*that = new vvp_darray_vec2(array_.size(), word_wid_);

      for (size_t idx = 0 ; idx < array_.size() ; idx += 1)
	    that->array_[idx] = array_[idx];

      return that;
}

vvp_vector4_t vvp_darray_vec2::get_bitstream(bool)
{
      vvp_vector4_t vec(array_.size() * word_wid_, BIT4_0);

      unsigned adx = 0;
      unsigned vdx = vec.size();
      while (vdx > 0) {
            vdx -= word_wid_;
            for (unsigned bdx = 0; bdx < word_wid_; bdx += 1) {
                  if (array_[adx].value(bdx))
                        vec.set_bit(vdx+bdx, BIT4_1);
            }
            adx++;
      }

      return vec;
}

vvp_darray_object::~vvp_darray_object()
{
}

size_t vvp_darray_object::get_size() const
{
      return array_.size();
}

void vvp_darray_object::set_word(unsigned adr, const vvp_object_t&value)
{
      if (adr >= array_.size())
	    return;
      array_[adr] = value;
}

void vvp_darray_object::get_word(unsigned adr, vvp_object_t&value)
{
      if (adr >= array_.size()) {
	    value = vvp_object_t();
	    return;
      }

      value = array_[adr];
}

void vvp_darray_object::shallow_copy(const vvp_object*obj)
{
      const vvp_darray_object*that = dynamic_cast<const vvp_darray_object*>(obj);
      assert(that);

      unsigned num_items = min(array_.size(), that->array_.size());
      for (unsigned idx = 0 ; idx < num_items ; idx += 1)
	    array_[idx] = that->array_[idx];
}

void vvp_darray_object::reverse_elems(void)
{
      size_t n = array_.size();
      for (size_t idx = 0 ; idx < n/2 ; idx += 1) {
	    std::swap(array_[idx], array_[n-1-idx]);
      }
}

void vvp_darray_object::sort_elems(bool ascending)
{
      if (ascending) {
	    std::sort(array_.begin(), array_.end(),
		      [](const vvp_object_t&a, const vvp_object_t&b) {
			    return a.sort_order_key() < b.sort_order_key();
		      });
      } else {
	    std::sort(array_.begin(), array_.end(),
		      [](const vvp_object_t&a, const vvp_object_t&b) {
			    return a.sort_order_key() > b.sort_order_key();
		      });
      }
}

void vvp_darray_object::shuffle_elems(void)
{
      std::shuffle(array_.begin(), array_.end(), shuffle_rng());
}

vvp_darray_real::~vvp_darray_real()
{
}

size_t vvp_darray_real::get_size() const
{
      return array_.size();
}

void vvp_darray_real::set_word(unsigned adr, double value)
{
      if (adr >= array_.size())
	    return;
      array_[adr] = value;
}

void vvp_darray_real::get_word(unsigned adr, double&value)
{
      if (adr >= array_.size()) {
	    value = 0.0;
	    return;
      }

      value = array_[adr];
}

void vvp_darray_real::shallow_copy(const vvp_object*obj)
{
      const vvp_darray_real*that = dynamic_cast<const vvp_darray_real*>(obj);
      assert(that);

      unsigned num_items = min(array_.size(), that->array_.size());
      for (unsigned idx = 0 ; idx < num_items ; idx += 1)
	    array_[idx] = that->array_[idx];
}

void vvp_darray_real::reverse_elems(void)
{
      size_t n = array_.size();
      for (size_t idx = 0 ; idx < n/2 ; idx += 1) {
	    std::swap(array_[idx], array_[n-1-idx]);
      }
}

void vvp_darray_real::sort_elems(bool ascending)
{
      if (ascending) std::sort(array_.begin(), array_.end());
      else std::sort(array_.begin(), array_.end(), std::greater<double>());
}

void vvp_darray_real::shuffle_elems(void)
{
      std::shuffle(array_.begin(), array_.end(), shuffle_rng());
}

vvp_object* vvp_darray_real::duplicate(void) const
{
      vvp_darray_real*that = new vvp_darray_real(array_.size());

      for (size_t idx = 0 ; idx < array_.size() ; idx += 1)
	    that->array_[idx] = array_[idx];

      return that;
}

vvp_vector4_t vvp_darray_real::get_bitstream(bool)
{
      const unsigned word_wid = sizeof(double) * 8;
      assert(word_wid == 64);

      vvp_vector4_t vec(array_.size() * word_wid, BIT4_0);

      unsigned adx = 0;
      unsigned vdx = vec.size();
      while (vdx > 0) {
            union {
                double   value;
                uint64_t bits;
            } word;
            word.value = array_[adx++];
            vdx -= word_wid;
            for (unsigned bdx = 0; bdx < word_wid; bdx += 1) {
                  if (word.bits & 1)
                        vec.set_bit(vdx+bdx, BIT4_1);
                  word.bits >>= 1;
            }
      }

      return vec;
}

vvp_darray_string::~vvp_darray_string()
{
}

size_t vvp_darray_string::get_size() const
{
      return array_.size();
}

void vvp_darray_string::set_word(unsigned adr, const string&value)
{
      if (adr >= array_.size())
	    return;
      array_[adr] = value;
}

void vvp_darray_string::get_word(unsigned adr, string&value)
{
      if (adr >= array_.size()) {
	    value = "";
	    return;
      }

      value = array_[adr];
}

void vvp_darray_string::shallow_copy(const vvp_object*obj)
{
      const vvp_darray_string*that = dynamic_cast<const vvp_darray_string*>(obj);
      assert(that);

      unsigned num_items = min(array_.size(), that->array_.size());
      for (unsigned idx = 0 ; idx < num_items ; idx += 1)
	    array_[idx] = that->array_[idx];
}

void vvp_darray_string::reverse_elems(void)
{
      size_t n = array_.size();
      for (size_t idx = 0 ; idx < n/2 ; idx += 1) {
	    std::swap(array_[idx], array_[n-1-idx]);
      }
}

void vvp_darray_string::sort_elems(bool ascending)
{
      if (ascending) std::sort(array_.begin(), array_.end());
      else std::sort(array_.begin(), array_.end(), std::greater<string>());
}

void vvp_darray_string::shuffle_elems(void)
{
      std::shuffle(array_.begin(), array_.end(), shuffle_rng());
}

vvp_object* vvp_darray_string::duplicate(void) const
{
      vvp_darray_string*that = new vvp_darray_string(array_.size());

      for (size_t idx = 0 ; idx < array_.size() ; idx += 1)
	    that->array_[idx] = array_[idx];

      return that;
}

vvp_queue::~vvp_queue()
{
}

void vvp_queue::copy_elems(vvp_object_t, unsigned)
{
      cerr << "Sorry: copy_elems() not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::set_word_max(unsigned, const vvp_vector4_t&, unsigned)
{
      cerr << "XXXX set_word_max(vvp_vector4_t) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::insert(unsigned, const vvp_vector4_t&, unsigned)
{
      cerr << "XXXX insert(vvp_vector4_t) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::push_back(const vvp_vector4_t&, unsigned)
{
      cerr << "XXXX push_back(vvp_vector4_t) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::push_front(const vvp_vector4_t&, unsigned)
{
      cerr << "XXXX push_front(vvp_vector4_t) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::set_word_max(unsigned, double, unsigned)
{
      cerr << "XXXX set_word_max(double) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::insert(unsigned, double, unsigned)
{
      cerr << "XXXX set_word_max(double) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::push_back(double, unsigned)
{
      cerr << "XXXX push_back(double) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::push_front(double, unsigned)
{
      cerr << "XXXX push_front(double) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::set_word_max(unsigned, const vvp_object_t&, unsigned)
{
      cerr << "XXXX set_word_max(unsigned, vvp_object_t, unsigned) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::insert(unsigned, const vvp_object_t&, unsigned)
{
      cerr << "XXXX insert(unsigned, vvp_object_t, unsigned) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::push_back(const vvp_object_t&, unsigned)
{
      cerr << "XXXX push_back(vvp_object_t, unsigned) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::push_front(const vvp_object_t&, unsigned)
{
      cerr << "XXXX push_front(vvp_object_t, unsigned) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::set_word_max(unsigned, const string&, unsigned)
{
      cerr << "XXXX set_word_max(string) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::insert(unsigned, const string&, unsigned)
{
      cerr << "XXXX set_word_max(string) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::push_back(const string&, unsigned)
{
      cerr << "XXXX push_back(string) not implemented for " << typeid(*this).name() << endl;
}

void vvp_queue::push_front(const string&, unsigned)
{
      cerr << "XXXX push_front(string) not implemented for " << typeid(*this).name() << endl;
}

/*
 * Helper functions used while copying multiple elements into a queue.
 */
static void print_copy_is_too_big(size_t src_size, unsigned max_size, const string&qtype)
{
      cerr << get_fileline()
           << "Warning: queue<" << qtype << "> is bounded to have at most "
           << max_size << " elements, source has " << src_size << " elements." << endl;
}

static void print_copy_is_too_big(double&, size_t src_size, unsigned max_size)
{
      print_copy_is_too_big(src_size, max_size, "real");
}

static void print_copy_is_too_big(vvp_object_t&, size_t src_size, unsigned max_size)
{
      print_copy_is_too_big(src_size, max_size, "object");
}

static void print_copy_is_too_big(string&, size_t src_size, unsigned max_size)
{
      print_copy_is_too_big(src_size, max_size, "string");
}

static void print_copy_is_too_big(vvp_vector4_t&, size_t src_size, unsigned max_size)
{
      print_copy_is_too_big(src_size, max_size, "vector");
}

template <typename ELEM, class QTYPE, class SRC_TYPE>
static void copy_elements(QTYPE*queue, SRC_TYPE*src, unsigned max_size)
{
      size_t src_size = src->get_size();
      if ((max_size != 0) && (src_size > max_size)) {
	    ELEM tmp;
	    print_copy_is_too_big(tmp, src_size, max_size);
      }
      unsigned copy_size = ((src_size < max_size) ||
                            (max_size == 0)) ? src_size : max_size;
      if (copy_size < queue->get_size())
	    queue->erase_tail(copy_size);
      for (unsigned idx=0; idx < copy_size; ++idx) {
	    ELEM value;
	    src->get_word(idx, value);
	    queue->set_word_max(idx, value, max_size);
      }
}

void vvp_queue_real::copy_elems(vvp_object_t src, unsigned max_size)
{
      if (vvp_queue*src_queue = src.peek<vvp_queue>())
	    copy_elements<double, vvp_queue_real, vvp_queue>(this, src_queue, max_size);
      else if (vvp_darray*src_darray = src.peek<vvp_darray>())
	    copy_elements<double, vvp_queue_real, vvp_darray>(this, src_darray, max_size);
      else
	    cerr << get_fileline() << "Sorry: cannot copy object to real queue." << endl;
}

void vvp_queue_real::set_word_max(unsigned adr, double value, unsigned max_size)
{
      if (adr == queue.size())
	    if (!max_size || (queue.size() < max_size))
		  queue.push_back(value);
	    else
		  cerr << get_fileline()
		       << "Warning: assigning to queue<real>[" << adr << "] is"
		          " outside bound (" << max_size << "). " << value
		       << " was not added." << endl;
      else
	    set_word(adr, value);
}

void vvp_queue_real::set_word(unsigned adr, double value)
{
      if (adr < queue.size())
	    queue[adr] = value;
      else
	    cerr << get_fileline()
	         << "Warning: assigning to queue<real>[" << adr << "] is outside "
	            "of size (" << queue.size() << "). " << value
	         << " was not added." << endl;
}

void vvp_queue_real::get_word(unsigned adr, double&value)
{
      if (adr >= queue.size())
	    value = 0.0;
      else
	    value = queue[adr];
}

void vvp_queue_real::insert(unsigned idx, double value, unsigned max_size)
{
	// Inserting past the end of the queue
      if (idx > queue.size())
	    cerr << get_fileline()
	         << "Warning: inserting to queue<real>[" << idx << "] is "
	            "outside of size (" << queue.size() << "). " << value
	         << " was not added." << endl;
	// Inserting at the end
      else if (idx == queue.size())
	    if (!max_size || (queue.size() < max_size))
		  queue.push_back(value);
	    else
		  cerr << get_fileline()
		       << "Warning: inserting to queue<real>[" << idx << "] is"
		          " outside bound (" << max_size << "). " << value
		       << " was not added." << endl;
      else  {
	    if (max_size && (queue.size() == max_size)) {
		  cerr << get_fileline()
		       << "Warning: insert("<< idx << ", " << value << ") removed "
		       << queue.back() << " from already full bounded queue<real> ["
		       << max_size << "]." << endl;
		  queue.pop_back();
	    }
	    queue.insert(queue.begin()+idx, value);
      }
}

void vvp_queue_real::push_back(double value, unsigned max_size)
{
      if (!max_size || (queue.size() < max_size))
	    queue.push_back(value);
      else
	    cerr << get_fileline()
	         << "Warning: push_back(" << value
	         << ") skipped for already full bounded queue<real> ["
	         << max_size << "]." << endl;
}

void vvp_queue_real::push_front(double value, unsigned max_size)
{
      if (max_size && (queue.size() == max_size)) {
	    cerr << get_fileline()
	         << "Warning: push_front(" << value << ") removed "
	         << queue.back() << " from already full bounded queue<real> ["
	         << max_size << "]." << endl;
	    queue.pop_back();
      }
      queue.push_front(value);
}

void vvp_queue_real::erase(unsigned idx)
{
      assert(queue.size() > idx);
      queue.erase(queue.begin()+idx);
}

void vvp_queue_real::erase_tail(unsigned idx)
{
      assert(queue.size() >= idx);
      if (queue.size() > idx)
	    queue.resize(idx);
}

void vvp_queue_string::copy_elems(vvp_object_t src, unsigned max_size)
{
      if (vvp_queue*src_queue = src.peek<vvp_queue>())
	    copy_elements<string, vvp_queue_string, vvp_queue>(this, src_queue, max_size);
      else if (vvp_darray*src_darray = src.peek<vvp_darray>())
	    copy_elements<string, vvp_queue_string, vvp_darray>(this, src_darray, max_size);
      else
	    cerr << get_fileline() << "Sorry: cannot copy object to string queue." << endl;
}

void vvp_queue_string::set_word_max(unsigned adr, const string&value, unsigned max_size)
{
      if (adr == queue.size())
	    if (!max_size || (queue.size() < max_size))
		  queue.push_back(value);
	    else
		  cerr << get_fileline()
		       << "Warning: assigning to queue<string>[" << adr << "] is"
		          " outside bound (" << max_size << "). \"" << value
		       << "\" was not added." << endl;
      else
	    set_word(adr, value);
}

void vvp_queue_string::set_word(unsigned adr, const string&value)
{
      if (adr < queue.size())
	    queue[adr] = value;
      else
	    cerr << get_fileline()
	         << "Warning: assigning to queue<string>[" << adr << "] is outside "
	            "of size (" << queue.size() << "). \"" << value
	         << "\" was not added." << endl;
}

void vvp_queue_string::get_word(unsigned adr, string&value)
{
      if (adr >= queue.size())
	    value = "";
      else
	    value = queue[adr];
}

void vvp_queue_string::insert(unsigned idx, const string&value, unsigned max_size)
{
	// Inserting past the end of the queue
      if (idx > queue.size())
	    cerr << get_fileline()
	         << "Warning: inserting to queue<string>[" << idx << "] is "
	            "outside of size (" << queue.size() << "). \"" << value
	         << "\" was not added." << endl;
	// Inserting at the end
      else if (idx == queue.size())
	    if (!max_size || (queue.size() < max_size))
		  queue.push_back(value);
	    else
		  cerr << get_fileline()
		       << "Warning: inserting to queue<string>[" << idx << "] is"
		          " outside bound (" << max_size << "). \"" << value
		       << "\" was not added." << endl;
      else  {
	    if (max_size && (queue.size() == max_size)) {
		  cerr << get_fileline()
		       << "Warning: insert("<< idx << ", \"" << value << "\") removed \""
		       << queue.back() << "\" from already full bounded queue<string> ["
		       << max_size << "]." << endl;
		  queue.pop_back();
	    }
	    queue.insert(queue.begin()+idx, value);
      }
}

void vvp_queue_string::push_back(const string&value, unsigned max_size)
{
      if (!max_size || (queue.size() < max_size))
	    queue.push_back(value);
      else
	    cerr << get_fileline()
	         << "Warning: push_back(\"" << value
	         << "\") skipped for already full bounded queue<string> ["
	         << max_size << "]." << endl;
}

void vvp_queue_string::push_front(const string&value, unsigned max_size)
{
      if (max_size && (queue.size() == max_size)) {
	    cerr << get_fileline()
	         << "Warning: push_front(\"" << value << "\") removed \""
	         << queue.back() << "\" from already full bounded queue<string> ["
	         << max_size << "]." << endl;
	    queue.pop_back();
      }
      queue.push_front(value);
}

void vvp_queue_string::erase(unsigned idx)
{
      assert(queue.size() > idx);
      queue.erase(queue.begin()+idx);
}

void vvp_queue_string::erase_tail(unsigned idx)
{
      assert(queue.size() >= idx);
      if (queue.size() > idx)
	    queue.resize(idx);
}

void vvp_queue_object::copy_elems(vvp_object_t src, unsigned max_size)
{
      if (vvp_queue*src_queue = src.peek<vvp_queue>())
	    copy_elements<vvp_object_t, vvp_queue_object, vvp_queue>(this, src_queue, max_size);
      else if (vvp_darray*src_darray = src.peek<vvp_darray>())
	    copy_elements<vvp_object_t, vvp_queue_object, vvp_darray>(this, src_darray, max_size);
      else
	    cerr << get_fileline() << "Sorry: cannot copy object to object queue." << endl;
}

void vvp_queue_object::set_word_max(unsigned adr, const vvp_object_t&value, unsigned max_size)
{
      if (adr == queue.size())
	    if (!max_size || (queue.size() < max_size))
		  queue.push_back(value);
	    else
		  cerr << get_fileline()
		       << "Warning: assigning to queue<object>[" << adr << "] is"
		          " outside bound (" << max_size << "). The object"
		          " was not added." << endl;
      else
	    set_word(adr, value);
}

void vvp_queue_object::set_word(unsigned adr, const vvp_object_t&value)
{
      if (adr < queue.size())
	    queue[adr] = value;
      else
	    cerr << get_fileline()
	         << "Warning: assigning to queue<object>[" << adr << "] is outside "
	            "of size (" << queue.size() << "). The object was not added."
	         << endl;
}

void vvp_queue_object::get_word(unsigned adr, vvp_object_t&value)
{
      if (adr >= queue.size())
	    value = vvp_object_t();
      else
	    value = queue[adr];
}

void vvp_queue_object::insert(unsigned idx, const vvp_object_t&value, unsigned max_size)
{
	// Inserting past the end of the queue
      if (idx > queue.size())
	    cerr << get_fileline()
	         << "Warning: inserting to queue<object>[" << idx << "] is "
	            "outside of size (" << queue.size() << "). The object was"
	            " not added." << endl;
	// Inserting at the end
      else if (idx == queue.size())
	    if (!max_size || (queue.size() < max_size))
		  queue.push_back(value);
	    else
		  cerr << get_fileline()
		       << "Warning: inserting to queue<object>[" << idx << "] is"
		          " outside bound (" << max_size << "). The object was"
		          " not added." << endl;
      else  {
	    if (max_size && (queue.size() == max_size)) {
		  cerr << get_fileline()
		       << "Warning: insert(" << idx << ", <object>) removed the"
		          " last object from already full bounded queue<object> ["
		       << max_size << "]." << endl;
		  queue.pop_back();
	    }
	    queue.insert(queue.begin()+idx, value);
      }
}

void vvp_queue_object::push_back(const vvp_object_t&value, unsigned max_size)
{
      if (!max_size || (queue.size() < max_size))
	    queue.push_back(value);
      else
	    cerr << get_fileline()
	         << "Warning: push_back(<object>) skipped for already full"
	            " bounded queue<object> [" << max_size << "]." << endl;
}

void vvp_queue_object::push_front(const vvp_object_t&value, unsigned max_size)
{
      if (max_size && (queue.size() == max_size)) {
	    cerr << get_fileline()
	         << "Warning: push_front(<object>) removed the last object from"
	            " already full bounded queue<object> [" << max_size << "]."
	         << endl;
	    queue.pop_back();
      }
      queue.push_front(value);
}

void vvp_queue_object::erase(unsigned idx)
{
      assert(queue.size() > idx);
      queue.erase(queue.begin()+idx);
}

void vvp_queue_object::erase_tail(unsigned idx)
{
      assert(queue.size() >= idx);
      if (queue.size() > idx)
	    queue.resize(idx);
}

void vvp_queue_object::reverse_elems(void)
{
      std::reverse(queue.begin(), queue.end());
}

void vvp_queue_object::sort_elems(bool ascending)
{
      if (ascending) {
	    std::sort(queue.begin(), queue.end(),
		      [](const vvp_object_t&a, const vvp_object_t&b) {
			    return a.sort_order_key() < b.sort_order_key();
		      });
      } else {
	    std::sort(queue.begin(), queue.end(),
		      [](const vvp_object_t&a, const vvp_object_t&b) {
			    return a.sort_order_key() > b.sort_order_key();
		      });
      }
}

void vvp_queue_object::shuffle_elems(void)
{
      std::shuffle(queue.begin(), queue.end(), shuffle_rng());
}

void vvp_queue_real::reverse_elems(void)
{
      std::reverse(queue.begin(), queue.end());
}

void vvp_queue_string::reverse_elems(void)
{
      std::reverse(queue.begin(), queue.end());
}

void vvp_queue_real::sort_elems(bool ascending)
{
      if (ascending) std::sort(queue.begin(), queue.end());
      else std::sort(queue.begin(), queue.end(), std::greater<double>());
}

void vvp_queue_real::sort_values(vvp_darray&values, bool descending) const
{
      if (queue.size() < 2 || values.get_size() != queue.size()) return;

      std::vector<unsigned> order(queue.size());
      std::iota(order.begin(), order.end(), 0U);

      std::stable_sort(order.begin(), order.end(),
	    [this, descending](unsigned a, unsigned b) {
		  return descending ? queue[b] < queue[a]
				    : queue[a] < queue[b];
	    });

      apply_sort_order(values, order);
}

void vvp_queue_real::shuffle_elems(void)
{
      std::shuffle(queue.begin(), queue.end(), shuffle_rng());
}

void vvp_queue_string::sort_elems(bool ascending)
{
      if (ascending) std::sort(queue.begin(), queue.end());
      else std::sort(queue.begin(), queue.end(), std::greater<string>());
}

void vvp_queue_string::sort_values(vvp_darray&values, bool descending) const
{
      if (queue.size() < 2 || values.get_size() != queue.size()) return;

      std::vector<unsigned> order(queue.size());
      std::iota(order.begin(), order.end(), 0U);

      std::stable_sort(order.begin(), order.end(),
	    [this, descending](unsigned a, unsigned b) {
		  return descending ? queue[b] < queue[a]
				    : queue[a] < queue[b];
	    });

      apply_sort_order(values, order);
}

void vvp_queue_string::shuffle_elems(void)
{
      std::shuffle(queue.begin(), queue.end(), shuffle_rng());
}

void vvp_queue_vec4::copy_elems(vvp_object_t src, unsigned max_size)
{
      if (vvp_queue*src_queue = src.peek<vvp_queue>())
	    copy_elements<vvp_vector4_t, vvp_queue_vec4, vvp_queue>(this, src_queue, max_size);
      else if (vvp_darray*src_darray = src.peek<vvp_darray>())
	    copy_elements<vvp_vector4_t, vvp_queue_vec4, vvp_darray>(this, src_darray, max_size);
      else
	    cerr << get_fileline() << "Sorry: cannot copy object to vector queue." << endl;
}

void vvp_queue_vec4::set_word_max(unsigned adr, const vvp_vector4_t&value, unsigned max_size)
{
      assert(value.size() == word_wid_);
      if (adr == queue.size())
	    if (!max_size || (queue.size() < max_size))
		  queue.push_back(value);
	    else
		  cerr << get_fileline()
		       << "Warning: assigning to queue<vector>[" << adr << "] is"
		          " outside bound (" << max_size << "). " << value
		       << " was not added." << endl;
      else
	    set_word(adr, value);
}

void vvp_queue_vec4::set_word(unsigned adr, const vvp_vector4_t&value)
{
      assert(value.size() == word_wid_);
      if (adr < queue.size())
	    queue[adr] = value;
      else
	    cerr << get_fileline()
	         << "Warning: assigning to queue<vector>[" << adr << "] is outside "
	            "of size (" << queue.size() << "). " << value
	         << " was not added." << endl;
}

void vvp_queue_vec4::get_word(unsigned adr, vvp_vector4_t&value)
{
	/*
	 * Return an undefined value of the element width for an out of
	 * range address. An empty queue has no element to take the width
	 * from, hence the saved element width is used.
	 */
      if (adr >= queue.size()) {
	    value = vvp_vector4_t(word_wid_, BIT4_X);
	    return;
      }
      value = queue[adr];
      assert(value.size() == word_wid_);
}

void vvp_queue_vec4::insert(unsigned idx, const vvp_vector4_t&value, unsigned max_size)
{
      assert(value.size() == word_wid_);

	// Inserting past the end of the queue
      if (idx > queue.size())
	    cerr << get_fileline()
	         << "Warning: inserting to queue<vector[" << value.size()
	         << "]>[" << idx << "] is outside of size (" << queue.size()
	         << "). " << value << " was not added." << endl;
	// Inserting at the end
      else if (idx == queue.size())
	    if (!max_size || (queue.size() < max_size))
		  queue.push_back(value);
	    else
		  cerr << get_fileline()
		       << "Warning: inserting to queue<vector[" << value.size()
		       << "]>[" << idx << "] is outside bound (" << max_size
		       << "). " << value << " was not added." << endl;
      else  {
	    if (max_size && (queue.size() == max_size)) {
		  cerr << get_fileline()
		       << "Warning: insert("<< idx << ", " << value << ") removed "
		       << queue.back() << " from already full bounded queue<vector["
		       << value.size() << "]> [" << max_size << "]." << endl;
		  queue.pop_back();
	    }
	    queue.insert(queue.begin()+idx, value);
      }
}

void vvp_queue_vec4::push_back(const vvp_vector4_t&value, unsigned max_size)
{
      assert(value.size() == word_wid_);
      if (!max_size || (queue.size() < max_size))
	    queue.push_back(value);
      else
	    cerr << get_fileline()
	         << "Warning: push_back(" << value
	         << ") skipped for already full bounded queue<vector["
	         << value.size() << "]> [" << max_size << "]." << endl;
}

void vvp_queue_vec4::push_front(const vvp_vector4_t&value, unsigned max_size)
{
      assert(value.size() == word_wid_);
      if (max_size && (queue.size() == max_size)) {
	    cerr << get_fileline()
	         << "Warning: push_front(" << value << ") removed "
	         << queue.back() << " from already full bounded queue<vector["
	         << value.size() << "]> [" << max_size << "]." << endl;
	    queue.pop_back();
      }
      queue.push_front(value);
}

void vvp_queue_vec4::erase(unsigned idx)
{
      assert(queue.size() > idx);
      queue.erase(queue.begin()+idx);
}

void vvp_queue_vec4::erase_tail(unsigned idx)
{
      assert(queue.size() >= idx);
      if (queue.size() > idx)
	    queue.resize(idx);
}

void vvp_queue_vec4::reverse_elems(void)
{
      std::reverse(queue.begin(), queue.end());
}

void vvp_queue_vec4::sort_elems(bool ascending)
{
      if (ascending) {
	    std::sort(queue.begin(), queue.end(), vec4_lt_unsigned);
      } else {
	    std::sort(queue.begin(), queue.end(),
		      [](const vvp_vector4_t&a, const vvp_vector4_t&b) {
			    return vec4_lt_unsigned(b, a);
		      });
      }
}

void vvp_queue_vec4::sort_elems_signed(bool ascending)
{
      if (ascending) {
	    std::sort(queue.begin(), queue.end(), vec4_lt_signed);
      } else {
	    std::sort(queue.begin(), queue.end(),
		      [](const vvp_vector4_t&a, const vvp_vector4_t&b) {
			    return vec4_lt_signed(b, a);
		      });
      }
}

/* Use this queue as the keys for an in-place sort of the original values. */
void vvp_queue_vec4::sort_values(vvp_darray&values, bool descending,
				 bool is_signed) const
{
      if (queue.size() < 2 || values.get_size() != queue.size()) return;

      std::vector<unsigned> order(queue.size());
      std::iota(order.begin(), order.end(), 0U);

      /* X/Z keys cannot be compared numerically. Keep them together at
         the end so the comparator is a strict weak ordering. */
      auto known_end = std::stable_partition(order.begin(), order.end(),
	    [this](unsigned idx) { return !queue[idx].has_xz(); });
      auto less = is_signed ? vec4_lt_signed : vec4_lt_unsigned;
      std::stable_sort(order.begin(), known_end,
	    [this, descending, less](unsigned a, unsigned b) {
		  return descending ? less(queue[b], queue[a])
				    : less(queue[a], queue[b]);
	    });

      apply_sort_order(values, order);
}

void vvp_queue_vec4::shuffle_elems(void)
{
      std::shuffle(queue.begin(), queue.end(), shuffle_rng());
}

vvp_assoc::vvp_assoc(key_kind_t key_kind, elem_kind_t elem_kind, unsigned wid)
: key_kind_(key_kind), elem_kind_(elem_kind), wid_(wid),
  keys_(key_less{key_kind == KEY_WILDCARD})
{
}

vvp_assoc::~vvp_assoc()
{
}

vvp_assoc* vvp_assoc::create(const char*code)
{
      key_kind_t key_kind;
      switch (code[0]) {
	  case 'S':
	    key_kind = KEY_STRING;
	    break;
	  case 'u':
	    key_kind = KEY_UNSIGNED;
	    break;
	  case 's':
	    key_kind = KEY_SIGNED;
	    break;
	  case 'w':
	    key_kind = KEY_WILDCARD;
	    break;
	  default:
	    return nullptr;
      }
      if (code[1] != ':')
	    return nullptr;

      const char*elem = code + 2;
      if (elem[0] == 's' && (elem[1] == 'b' || elem[1] == 'v'))
	    elem += 1;

      unsigned wid = 0;
      elem_kind_t elem_kind;
      switch (elem[0]) {
	  case 'b':
	    elem_kind = ELEM_VEC2;
	    wid = strtoul(elem + 1, nullptr, 10);
	    break;
	  case 'v':
	    elem_kind = ELEM_VEC4;
	    wid = strtoul(elem + 1, nullptr, 10);
	    break;
	  case 'r':
	    elem_kind = ELEM_REAL;
	    break;
	  case 'S':
	    elem_kind = ELEM_STRING;
	    break;
	  case 'o':
	    elem_kind = ELEM_OBJECT;
	    break;
	  default:
	    return nullptr;
      }

      return new vvp_assoc(key_kind, elem_kind, wid);
}

bool vvp_assoc::key_less::operator() (const std::string&a,
				      const std::string&b) const
{
      if (by_length && a.size() != b.size())
	    return a.size() < b.size();
      return a < b;
}

size_t vvp_assoc::get_size(void) const
{
      return keys_.size();
}

bool vvp_assoc::encode_key(const vvp_vector4_t&val, std::string&key) const
{
      unsigned wid = val.size();
      key.clear();
      key.reserve(wid);
      for (unsigned idx = wid ; idx > 0 ; idx -= 1) {
	    switch (val.value(idx - 1)) {
		case BIT4_0:
		  key.push_back('0');
		  break;
		case BIT4_1:
		  key.push_back('1');
		  break;
		default:
		  return false;
	    }
      }

      if (key_kind_ == KEY_SIGNED && wid > 0)
	    key[0] = key[0] == '0' ? '1' : '0';

      if (key_kind_ == KEY_WILDCARD) {
	    size_t first = key.find('1');
	    key.erase(0, first == std::string::npos ? key.size() : first);
      }

      return true;
}

void vvp_assoc::decode_key(const std::string&key, vvp_vector4_t&val) const
{
      unsigned wid = val.size();
      size_t len = key.size();
      bool sign = key_kind_ == KEY_SIGNED && len > 0 && key[0] == '0';
      for (unsigned idx = 0 ; idx < wid ; idx += 1) {
	    bool bit;
	    if (idx < len) {
		  size_t pos = len - 1 - idx;
		  bit = key[pos] == '1';
		  if (pos == 0 && key_kind_ == KEY_SIGNED)
			bit = !bit;
	    } else {
		  bit = sign;
	    }
	    val.set_bit(idx, bit ? BIT4_1 : BIT4_0);
      }
}

bool vvp_assoc::find(const std::string&key, unsigned&slot) const
{
      auto cur = keys_.find(key);
      if (cur == keys_.end())
	    return false;
      slot = cur->second;
      return true;
}

bool vvp_assoc::slot_used_(unsigned slot) const
{
      return slot < slot_keys_.size() && slot_keys_[slot] != keys_.end();
}

void vvp_assoc::add_slot_()
{
      slot_keys_.push_back(keys_.end());
      switch (elem_kind_) {
	  case ELEM_VEC4:
	  case ELEM_VEC2:
	    vec_.emplace_back();
	    break;
	  case ELEM_REAL:
	    real_.push_back(0.0);
	    break;
	  case ELEM_STRING:
	    str_.emplace_back();
	    break;
	  case ELEM_OBJECT:
	    obj_.emplace_back();
	    break;
      }
}

/* Give a new entry the default value of its element type. */
void vvp_assoc::init_slot_(unsigned slot)
{
      switch (elem_kind_) {
	  case ELEM_VEC4:
	    vec_[slot] = vvp_vector4_t(wid_, BIT4_X);
	    break;
	  case ELEM_VEC2:
	    vec_[slot] = vvp_vector4_t(wid_, BIT4_0);
	    break;
	  case ELEM_REAL:
	    real_[slot] = 0.0;
	    break;
	  case ELEM_STRING:
	    str_[slot].clear();
	    break;
	  case ELEM_OBJECT:
	    obj_[slot] = vvp_object_t();
	    break;
      }
}

/* Release what a deleted entry holds. */
void vvp_assoc::free_slot_(unsigned slot)
{
      switch (elem_kind_) {
	  case ELEM_VEC4:
	  case ELEM_VEC2:
	    vec_[slot] = vvp_vector4_t();
	    break;
	  case ELEM_REAL:
	    break;
	  case ELEM_STRING:
	    std::string().swap(str_[slot]);
	    break;
	  case ELEM_OBJECT:
	    obj_[slot] = vvp_object_t();
	    break;
      }
}

unsigned vvp_assoc::insert(const std::string&key)
{
      std::pair<key_map_t::iterator, bool> res = keys_.insert(std::make_pair(key, 0U));
      if (!res.second)
	    return res.first->second;

      unsigned slot;
      if (free_.empty()) {
	    slot = slot_keys_.size();
	    add_slot_();
      } else {
	    slot = free_.back();
	    free_.pop_back();
      }

      res.first->second = slot;
      slot_keys_[slot] = res.first;
      init_slot_(slot);
      return slot;
}

void vvp_assoc::erase_slot(unsigned slot)
{
      if (!slot_used_(slot))
	    return;

      keys_.erase(slot_keys_[slot]);
      slot_keys_[slot] = keys_.end();
      free_slot_(slot);
      free_.push_back(slot);
}

bool vvp_assoc::step(int op, const std::string&from, std::string&to) const
{
      if (keys_.empty())
	    return false;

      switch (op) {
	  case 0:
	    to = keys_.begin()->first;
	    return true;
	  case 1:
	    to = keys_.rbegin()->first;
	    return true;
	  case 2: {
		auto cur = keys_.upper_bound(from);
		if (cur == keys_.end())
		      return false;
		to = cur->first;
		return true;
	  }
	  case 3: {
		auto cur = keys_.lower_bound(from);
		if (cur == keys_.begin())
		      return false;
		--cur;
		to = cur->first;
		return true;
	  }
	  default:
	    return false;
      }
}

/*
 * The word access methods take a slot from find() or insert(). A free
 * slot, or a value of a type other than the element type, reads as the
 * default value and is not written.
 */
void vvp_assoc::set_word(unsigned adr, const vvp_vector4_t&value)
{
      if (!slot_used_(adr) || (elem_kind_ != ELEM_VEC4 && elem_kind_ != ELEM_VEC2))
	    return;
      vvp_vector4_t&dst = vec_[adr];
      dst = value;
      if (dst.size() != wid_)
	    dst.resize(wid_);
      if (elem_kind_ == ELEM_VEC2) {
	    for (unsigned idx = 0 ; idx < wid_ ; idx += 1)
		  if (dst.value(idx) != BIT4_1)
			dst.set_bit(idx, BIT4_0);
      }
}

void vvp_assoc::get_word(unsigned adr, vvp_vector4_t&value)
{
      if (!slot_used_(adr) || (elem_kind_ != ELEM_VEC4 && elem_kind_ != ELEM_VEC2)) {
	    value = vvp_vector4_t(wid_, elem_kind_ == ELEM_VEC2 ? BIT4_0 : BIT4_X);
	    return;
      }
      value = vec_[adr];
}

void vvp_assoc::set_word(unsigned adr, double value)
{
      if (!slot_used_(adr) || elem_kind_ != ELEM_REAL)
	    return;
      real_[adr] = value;
}

void vvp_assoc::get_word(unsigned adr, double&value)
{
      if (!slot_used_(adr) || elem_kind_ != ELEM_REAL) {
	    value = 0.0;
	    return;
      }
      value = real_[adr];
}

void vvp_assoc::set_word(unsigned adr, const std::string&value)
{
      if (!slot_used_(adr) || elem_kind_ != ELEM_STRING)
	    return;
      str_[adr] = value;
}

void vvp_assoc::get_word(unsigned adr, std::string&value)
{
      if (!slot_used_(adr) || elem_kind_ != ELEM_STRING) {
	    value = "";
	    return;
      }
      value = str_[adr];
}

void vvp_assoc::set_word(unsigned adr, const vvp_object_t&value)
{
      if (!slot_used_(adr) || elem_kind_ != ELEM_OBJECT)
	    return;
      obj_[adr] = value;
}

void vvp_assoc::get_word(unsigned adr, vvp_object_t&value)
{
      if (!slot_used_(adr) || elem_kind_ != ELEM_OBJECT) {
	    value = vvp_object_t();
	    return;
      }
      value = obj_[adr];
}

void vvp_assoc::shallow_copy(const vvp_object*obj)
{
      const vvp_assoc*that = dynamic_cast<const vvp_assoc*>(obj);
      assert(that);
      key_kind_ = that->key_kind_;
      elem_kind_ = that->elem_kind_;
      wid_ = that->wid_;
      keys_ = that->keys_;
      free_ = that->free_;
      vec_ = that->vec_;
      real_ = that->real_;
      str_ = that->str_;
      obj_ = that->obj_;
	// The copied slots point at the keys of this map.
      key_map_t::const_iterator none = keys_.end();
      slot_keys_.assign(that->slot_keys_.size(), none);
      for (key_map_t::const_iterator cur = keys_.begin() ; cur != keys_.end() ; ++cur)
	    slot_keys_[cur->second] = cur;
}

vvp_object* vvp_assoc::duplicate(void) const
{
      vvp_assoc*res = new vvp_assoc(key_kind_, elem_kind_, wid_);
      res->shallow_copy(this);
      return res;
}
