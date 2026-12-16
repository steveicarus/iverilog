/*
 * Copyright (c) 2012-2020 Stephen Williams (steve@icarus.com)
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

# include  "netdarray.h"
# include  "netqueue.h"
# include  <iostream>

using namespace std;

netdarray_t::netdarray_t(ivl_type_t vec)
: netarray_t(vec)
{
}

netdarray_t::~netdarray_t()
{
}

ivl_variable_type_t netdarray_t::base_type(void) const
{
      return IVL_VT_DARRAY;
}

bool netdarray_t::test_equivalence(ivl_type_t that) const
{
      const netdarray_t* that_da = dynamic_cast<const netdarray_t*>(that);
      if (!that_da) return false;

	/* Queue vs unpacked dynamic array: same element type is assignable
	 * (e.g. int[$] = array.find_first(...), locator return is a queue). */
      if (base_type() != that->base_type()) {
	    if ((base_type() == IVL_VT_QUEUE &&
		 that->base_type() == IVL_VT_DARRAY) ||
		(base_type() == IVL_VT_DARRAY &&
		 that->base_type() == IVL_VT_QUEUE)) {
		  return element_type()->type_equivalent(that_da->element_type());
	    }
	    return false;
      }

      return test_compatibility(that);
}

bool netdarray_t::test_compatibility(ivl_type_t that) const
{
      // This will match both queues and dynamic arrays
      const netdarray_t *that_da = dynamic_cast<const netdarray_t*>(that);
      if (!that_da || dynamic_cast<const netassoc_t*>(that))
	    return false;

      return element_type()->type_equivalent(that_da->element_type());
}

netassoc_t::netassoc_t(ivl_type_t vec, ivl_type_t key_type)
: netdarray_t(vec), key_type_(key_type)
{
}

netassoc_t::~netassoc_t()
{
}

bool netassoc_t::string_key() const
{
      return key_type_ && key_type_->base_type() == IVL_VT_STRING;
}

bool netassoc_t::test_equivalence(ivl_type_t that) const
{
      return test_compatibility(that);
}

/*
 * Two associative arrays match when their element types are equivalent
 * and their index types are the same kind: both wildcard, both string, or
 * both integral of the same width and signedness (IEEE1800-2017 7.9.9).
 */
bool netassoc_t::test_compatibility(ivl_type_t that) const
{
      const netassoc_t *that_aa = dynamic_cast<const netassoc_t*>(that);
      if (!that_aa)
	    return false;

      if (!element_type()->type_equivalent(that_aa->element_type()))
	    return false;

      if (wildcard() || that_aa->wildcard())
	    return wildcard() == that_aa->wildcard();

      if (string_key() || that_aa->string_key())
	    return string_key() == that_aa->string_key();

      return key_type_->packed_width() == that_aa->key_type_->packed_width()
	  && key_type_->get_signed() == that_aa->key_type_->get_signed();
}
