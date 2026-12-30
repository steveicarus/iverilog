#ifndef IVL_netclass_H
#define IVL_netclass_H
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

# include  "LineInfo.h"
# include  "ivl_target.h"
# include  "nettypes.h"
# include  "property_qual.h"
# include  "named.h"
# include  <iostream>
# include  <list>
# include  <map>
# include  <vector>

class Design;
class NetEvent;
class NetExpr;
class NetNet;
class NetProcTop;
class NetScope;
class PClass;
class PExpr;

class netclass_t : public ivl_type_s {
    public:
      explicit netclass_t(perm_string class_name);
      ~netclass_t() override;

	// Set the property of the class during elaboration. Set the
	// name and type, and return true. If the name is already
	// present, then return false.
      bool set_property(perm_string pname, property_qualifier_t qual, ivl_type_t ptype);

	// Set the scope for the class. The scope has no parents and
	// is used for the elaboration of methods
	// (tasks/functions). In other words, this is the class itself.
      void set_class_scope(NetScope*cscope);

      inline const NetScope* class_scope(void) const { return class_scope_; }
      inline NetScope* class_scope(void) { return class_scope_; }

	// Set the scope for the class definition. This is the scope
	// where the class definition was encountered, and may be used
	// to locate symbols that the class definition may inherit
	// from its context. This can be nil, or a package or module
	// where a class is defined.
      void set_definition_scope(NetScope*dscope);

      NetScope*definition_scope(void) const;

	// The class declaration that this class is elaborated from.
      void set_pclass(PClass*p_class) { pclass_ = p_class; }
      PClass* pclass() const { return pclass_; }

	// A parameterized class is elaborated as declared, which is
	// also its default specialization, and once more for each
	// other set of parameter values that it is specialized
	// with. For a specialization, generic() returns the class as
	// declared, otherwise this class itself.
      const netclass_t* generic() const { return generic_ ? generic_ : this; }

	// A class with a parameter that has no default value has no
	// default specialization. It is only the template that the
	// specializations are made from, and is not elaborated.
      void set_template() { template_ = true; }
      bool is_template() const { return template_; }

	// The methods of a class with type parameters may not be valid for
	// the default types, so such a class is only elaborated if it is
	// used. Note a use as a type in the given scope. A use in a class
	// that is itself not used only counts once that class is used.
      bool has_type_params() const;
      void set_used(const NetScope*scope) const;
      bool is_used() const { return used_ || !has_type_params(); }

	// Return the specialization C#(...) of this class for the
	// given parameter value assignment, elaborating it if it does
	// not exist yet. The scope is where the assignment is used.
      const netclass_t* specialize(Design*des, NetScope*scope,
				   const LineInfo&loc,
				   const std::list<PExpr*>&by_order,
				   const std::list<named<PExpr*> >&by_name) const;

	// As an ivl_type_s object, the netclass is always an
	// ivl_VT_CLASS object.
      ivl_variable_type_t base_type() const override;

	// This is the name of the class type
      inline perm_string get_name() const { return name_; }

	// If this is derived from another class, then this method
	// returns a pointer to the super-class.
      inline const netclass_t* get_super() const { return super_; }
      void set_super(const netclass_t *super) { super_ = super; }

	// Get the number of properties in this class. Include
	// properties in the parent class.
      size_t get_properties(void) const;
	// Get information about each property.
      const char*get_prop_name(size_t idx) const;
      const netclass_t* get_prop_owner(size_t idx) const;
      property_qualifier_t get_prop_qual(size_t idx) const;
      ivl_type_t get_prop_type(size_t idx) const;

	// These methods are used by the elaborator to note the
	// initializer for constant properties. Properties start out
	// as not initialized, and when elaboration detects an
	// assignment to the property, it is marked initialized.
      bool get_prop_initialized(size_t idx) const;
      void set_prop_initialized(size_t idx) const;

      bool test_for_missing_initializers(void) const;

	// Map the name of a property to its index. Return <0 if the
	// name is not a property in the class.
      int property_idx_from_name(perm_string pname) const;

	// The task method scopes from the method name.
      NetScope*method_from_name(perm_string mname) const;

	// If the method is virtual, either because it was declared
	// "virtual" or because it overrides a virtual method of a base
	// class (IEEE1800-2017 8.20), return the base-most virtual
	// declaration that it implements. Otherwise return nil.
      static NetScope* virtual_root(NetScope*method);

	// The methods of the class, not including inherited methods.
      void add_method(NetScope*method) { methods_.push_back(method); }

	// Collect the virtual methods that are overridden in this
	// class or one of its base classes. Each entry is a virtual
	// declaration and the method that a call of it runs for an
	// object of this class.
      void virtual_table(std::vector<std::pair<NetScope*,NetScope*> >&table) const;

	// The methods of virtual_table() as seen by the code generator
	// (the overrides, the declaration is their ivl_scope_virtual_root).
      std::vector<ivl_scope_t>& virtual_scopes() const { return virtual_scopes_; }

	// Returns the constructor task method of the class. Might be nullptr if
	// there is nothing to do in the constructor.
      NetScope* get_constructor() const;

	// Find the elaborated signal (NetNet) for a static
	// property. Search by name. The signal is created by the
	// elaborate_sig pass.
      NetNet*find_static_property(perm_string name) const;

	// Find the elaborated event (NetEvent) for a static event
	// property. Search by name. The event is created by the
	// elaborate_sig pass.
      NetEvent*find_static_event(perm_string name) const;

	// Test if this scope is a method within the class. This is
	// used to check scope for handling the "local" property qualifier.
      bool test_scope_is_method(const NetScope*scope) const;

	// Test if this scope is a method within the class or a class derived
	// from it. This is used for the "protected" property qualifier.
      bool test_scope_is_subclass(const NetScope*scope) const;

	// Return the qualifier that prevents this scope from accessing the
	// property, or null if the access is allowed.
      const char*property_access_error(const NetScope*scope, size_t idx) const;

      void elaborate_sig(Design*des, PClass*p_class);
      void elaborate(Design*des, PClass*p_class);

	// Elaborate this unused class later, if it turns out to be used.
	// This keeps the place of its static initializers in the order of
	// the processes. Discard the class if it is still not used.
      void defer_elaborate(Design*des);
      void discard_unused(Design*des);

      void emit_scope(struct target_t*tgt) const;
      bool emit_defs(struct target_t*tgt) const;

      std::ostream& debug_dump(std::ostream&fd) const override;
      void dump_scope(std::ostream&fd) const;

      const NetExpr* get_parameter(Design *des, perm_string name,
				   ivl_type_t &par_type) const;

      void set_virtual(bool virtual_class) { virtual_class_ = virtual_class; }
      bool is_virtual() const { return virtual_class_; }

    protected:
      bool test_compatibility(ivl_type_t that) const override;

    private:
      perm_string name_;
	// If this is derived from another base class, point to it
	// here.
      const netclass_t*super_;
	// Map property names to property table index.
      std::map<perm_string,size_t> properties_;
	// Vector of properties.
      struct prop_t {
	    perm_string name;
	    property_qualifier_t qual;
	    ivl_type_t type;
	    mutable bool initialized_flag;
      };
      std::vector<prop_t> property_table_;

	// This holds task/function definitions for methods.
      NetScope*class_scope_;
      std::vector<NetScope*> methods_;
      mutable std::vector<ivl_scope_t> virtual_scopes_;

	// This holds the context for the class type definition.
      NetScope*definition_scope_;

      PClass*pclass_ = nullptr;
      const netclass_t*generic_ = nullptr;
      bool template_ = false;
      mutable bool used_ = false;
      NetProcTop*static_init_ = nullptr;
	// The classes that are used by this class while it is not used.
      mutable std::vector<const netclass_t*> uses_;
	// The specializations of this class, other than the default.
      mutable std::vector<netclass_t*> specializations_;
	// Set while the signals of the methods of the specializations of
	// this class are elaborated.
      mutable unsigned methods_in_sig_ = 0;

      bool virtual_class_;
};

inline NetScope*netclass_t::definition_scope(void) const
{
      return definition_scope_;
}

#endif /* IVL_netclass_H */
