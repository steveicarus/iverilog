/*
 * Copyright (c) 2012-2026 Stephen Williams (steve@icarus.com)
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

# include  "netclass.h"
# include  "netlist.h"
# include  <iostream>

using namespace std;

netclass_t::netclass_t(perm_string name)
: name_(name), super_(nullptr), class_scope_(0), definition_scope_(0), virtual_class_(false)
{
}

netclass_t::~netclass_t()
{
}

bool netclass_t::set_property(perm_string pname, property_qualifier_t qual,
			      ivl_type_t ptype)
{
      map<perm_string,size_t>::const_iterator cur;
      cur = properties_.find(pname);
      if (cur != properties_.end())
	    return false;

      prop_t tmp;
      tmp.name = pname;
      tmp.qual = qual;
      tmp.type = ptype;
      tmp.initialized_flag = false;
      property_table_.push_back(tmp);

      properties_[pname] = property_table_.size()-1;
      return true;
}

void netclass_t::set_class_scope(NetScope*class_scope__)
{
      assert(class_scope_ == 0);
      class_scope_ = class_scope__;
}

void netclass_t::set_definition_scope(NetScope*use_definition_scope)
{
      assert(definition_scope_ == 0);
      definition_scope_ = use_definition_scope;
}

ivl_variable_type_t netclass_t::base_type() const
{
      return IVL_VT_CLASS;
}

size_t netclass_t::get_properties(void) const
{
      size_t res = properties_.size();
      if (super_) res += super_->get_properties();
      return res;
}

int netclass_t::property_idx_from_name(perm_string pname) const
{
      map<perm_string,size_t>::const_iterator cur;
      cur = properties_.find(pname);
      if (cur == properties_.end()) {
	    if (super_)
		  return super_->property_idx_from_name(pname);
	    else
		  return -1;
      }

      int pidx = cur->second;
      if (super_) pidx += super_->get_properties();
      return pidx;
}

const char*netclass_t::get_prop_name(size_t idx) const
{
      size_t super_size = 0;
      if (super_) super_size = super_->get_properties();

      assert(idx < (super_size + property_table_.size()));
      if (idx < super_size)
	    return super_->get_prop_name(idx);
      else
	    return property_table_[idx-super_size].name;
}

const netclass_t* netclass_t::get_prop_owner(size_t idx) const
{
      size_t super_size = 0;
      if (super_) super_size = super_->get_properties();

      assert(idx < (super_size+property_table_.size()));
      if (idx < super_size)
	    return super_->get_prop_owner(idx);
      else
	    return this;
}

property_qualifier_t netclass_t::get_prop_qual(size_t idx) const
{
      size_t super_size = 0;
      if (super_) super_size = super_->get_properties();

      assert(idx < (super_size+property_table_.size()));
      if (idx < super_size)
	    return super_->get_prop_qual(idx);
      else
	    return property_table_[idx-super_size].qual;
}

ivl_type_t netclass_t::get_prop_type(size_t idx) const
{
      size_t super_size = 0;
      if (super_) super_size = super_->get_properties();

      assert(idx < (super_size+property_table_.size()));
      if (idx < super_size)
	    return super_->get_prop_type(idx);
      else
	    return property_table_[idx-super_size].type;
}

bool netclass_t::get_prop_initialized(size_t idx) const
{
      size_t super_size = 0;
      if (super_) super_size = super_->get_properties();

      assert(idx < (super_size+property_table_.size()));
      if (idx < super_size)
	    return super_->get_prop_initialized(idx);
      else
	    return property_table_[idx-super_size].initialized_flag;
}

void netclass_t::set_prop_initialized(size_t idx) const
{
      size_t super_size = 0;
      if (super_) super_size = super_->get_properties();

      assert(idx >= super_size && idx < (super_size+property_table_.size()));
      idx -= super_size;

      assert(! property_table_[idx].initialized_flag);
      property_table_[idx].initialized_flag = true;
}

bool netclass_t::test_for_missing_initializers() const
{
      for (size_t idx = 0 ; idx < property_table_.size() ; idx += 1) {
	    if (property_table_[idx].initialized_flag)
		  continue;
	    if (property_table_[idx].qual.test_const())
		  return true;
      }

      return false;
}

NetScope*netclass_t::method_from_name(perm_string name) const
{
      NetScope*task = class_scope_->child( hname_t(name) );
      if ((task == 0) && super_)
	    task = super_->method_from_name(name);
      return task;

}

NetScope* netclass_t::virtual_root(NetScope*method)
{
      const netclass_t*cls = method->parent()->class_def();
      if (cls && cls->super_) {
	    NetScope*base = cls->super_->method_from_name(method->basename());
	    if (base) {
		  if (NetScope*root = virtual_root(base))
			return root;
	    }
      }

      return method->is_virtual() ? method : nullptr;
}

void netclass_t::virtual_table(vector<pair<NetScope*,NetScope*> >&table) const
{
      if (super_)
	    super_->virtual_table(table);

      for (NetScope*method : methods_) {
	    NetScope*root = virtual_root(method);
	    if (root == 0 || root == method)
		  continue;

	      // An override in a derived class replaces the entry of
	      // the base class.
	    auto cur = table.begin();
	    while (cur != table.end() && cur->first != root)
		  ++cur;
	    if (cur != table.end())
		  cur->second = method;
	    else
		  table.push_back(make_pair(root, method));
      }
}

NetScope* netclass_t::get_constructor() const
{
      auto task = class_scope_->child(hname_t(perm_string::literal("new")));
      if (task)
	    return task;

      task = class_scope_->child(hname_t(perm_string::literal("new@")));
      if (task)
	    return task;

      if (super_)
	    return super_->get_constructor();

      return nullptr;
}

NetNet* netclass_t::find_static_property(perm_string name) const
{
      NetNet *net = class_scope_->find_signal(name);
      if (net)
	    return net;

      if (super_)
	    return super_->find_static_property(name);

      return nullptr;
}

NetEvent* netclass_t::find_static_event(perm_string name) const
{
      NetEvent *eve = class_scope_->find_event(name);
      if (eve)
	    return eve;

      if (super_)
	    return super_->find_static_event(name);

      return nullptr;
}

bool netclass_t::test_scope_is_method(const NetScope*scope) const
{
      while (scope && scope != class_scope_) {
	    scope = scope->parent();
      }

      if (scope == 0)
	    return false;
      else
	    return true;
}

bool netclass_t::test_scope_is_subclass(const NetScope*scope) const
{
      const NetScope*class_scope = scope ? scope->get_class_scope() : nullptr;
      const netclass_t*class_type = class_scope ? class_scope->class_def()
						: nullptr;
      while (class_type) {
	    if (class_type == this)
		  return true;
	    class_type = class_type->get_super();
      }

      return false;
}

const char*netclass_t::property_access_error(const NetScope*scope, size_t idx) const
{
      property_qualifier_t qual = get_prop_qual(idx);
      const netclass_t*owner = get_prop_owner(idx);
      if (qual.test_local() && !owner->test_scope_is_method(scope))
	    return "Local";
      if (qual.test_protected() && !owner->test_scope_is_subclass(scope))
	    return "Protected";

      return nullptr;
}

const char*netclass_t::method_access_error(const NetScope*scope,
					   const NetScope*method) const
{
      if (method->is_local_method() && !test_scope_is_method(scope))
	    return "Local";
      if (method->is_protected_method() && !test_scope_is_subclass(scope))
	    return "Protected";

      return nullptr;
}

const NetExpr* netclass_t::get_parameter(Design *des, perm_string name,
					 ivl_type_t &par_type) const
{
      return class_scope_->get_parameter(des, name, par_type);
}

bool netclass_t::test_compatibility(ivl_type_t that) const
{
      for (const netclass_t *class_type = dynamic_cast<const netclass_t *>(that);
	    class_type; class_type = class_type->get_super()) {
	    if (class_type == this)
		  return true;
      }

      return false;
}
