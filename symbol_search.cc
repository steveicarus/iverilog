/*
 * Copyright (c) 2003-2026 Stephen Williams (steve@icarus.com)
 * Copyright CERN 2012 / Stephen Williams (steve@icarus.com)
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

# include  "netlist.h"
# include  "netclass.h"
# include  "netparray.h"
# include  "netmisc.h"
# include  "compiler.h"
# include  "PPackage.h"
# include  "PWire.h"
# include  "PClass.h"
# include  "PModport.h"
# include  "ivl_assert.h"
# include  <algorithm>
# include  <set>

using namespace std;

bool symbol_search_results::require_non_type(const LineInfo *li,
					      Design *des,
					      const char *use) const
{
      if (!type_def)
	    return true;

      cerr << li->get_fileline() << ": error: Type name `" << path_head
	   << "' cannot be used " << use << "." << endl;
      cerr << type_def->get_fileline() << ":      : The type was declared here."
	   << endl;
      des->errors += 1;
      return false;
}

enum class scope_object_search_result_t {
      not_found,
      found,
      failed
};

/*
 * After a warning for a use before the declaration, a net or event is visible
 * from that use on. The name in a dimension must not depend on a warning.
 */
template <class T> static unsigned int declared_pos(const T *obj,
						    unsigned int flags)
{
      if (flags & SYMBOL_SEARCH_DIMENSION)
	    return obj->lexical_pos();
      return std::min(obj->lexical_pos(), obj->warned_use_pos());
}

static scope_object_search_result_t symbol_search_scope_objects(
      const LineInfo *li, Design *des, NetScope *scope,
      NetScope *start_scope, const pform_name_t &path,
      const name_component_t &path_tail, unsigned int visibility_pos,
      struct symbol_search_results *res, unsigned int flags)
{
      const bool strict_declaration_order =
	    flags & SYMBOL_SEARCH_STRICT_DECLARATION_ORDER;
      const bool enforce_net_var_declaration_order =
	    gn_strict_net_var_declaration || strict_declaration_order ||
	    (flags & SYMBOL_SEARCH_DIMENSION);
      const bool enforce_parameter_declaration_order =
	    gn_strict_parameter_declaration || strict_declaration_order;

      // Special case `super` keyword. Return the `this` object, but
      // with the type of the base class.
      if (path_tail.name == perm_string::literal(SUPER_TOKEN)) {
	    if (NetNet *net = scope->find_signal(
		      perm_string::literal(THIS_TOKEN))) {
		  const netclass_t *class_type =
			dynamic_cast<const netclass_t*>(net->net_type());
		  ivl_assert(*li, class_type);
		  if (!class_type->get_super()) {
			if (flags & SYMBOL_SEARCH_QUIET)
			      return scope_object_search_result_t::failed;
			cerr << li->get_fileline() << ": error: "
			     << "Class " << class_type->get_name()
			     << " uses `super` without a base class."
			     << endl;
			des->errors += 1;
			return scope_object_search_result_t::failed;
		  }
		  pform_name_t path_head = path;
		  path_head.push_back(path_tail);
		  res->scope = scope;
		  res->net = net;
		  res->type = class_type->get_super();
		  res->path_head = path_head;
		  return scope_object_search_result_t::found;
	    }
	    return scope_object_search_result_t::not_found;
      }

      if (path_tail.name == perm_string::literal(THIS_TOKEN)
	  && scope->is_static_method()) {
	    if (flags & SYMBOL_SEARCH_QUIET)
		  return scope_object_search_result_t::failed;
	    cerr << li->get_fileline() << ": error: `this' can not be used in "
		 << "a static method." << endl;
	    des->errors += 1;
	    return scope_object_search_result_t::failed;
      }

      if (NetNet *net = scope->find_signal(path_tail.name)) {
	    bool decl_after_use = !(declared_pos(net, flags) <= visibility_pos);
	    if (!enforce_net_var_declaration_order || !decl_after_use) {
		  pform_name_t path_head = path;
		  path_head.push_back(path_tail);
		  res->scope = scope;
		  res->net = net;
		  res->type = net->net_type();
		  res->path_head = path_head;
		  if (warn_decl_after_use && decl_after_use) {
			cerr << li->get_fileline()
			     << ": warning: net/variable `" << path_tail.name
			     << "` used before declaration." << endl;
			cerr << net->get_fileline()
			     << ":        : the net/variable is declared here."
			     << endl;
			// suppress further warnings for this net
			net->warned_use_pos(visibility_pos);
		  }
		  return scope_object_search_result_t::found;
	    } else if (!res->decl_after_use) {
		  res->decl_after_use = net;
	    }
      }

      if (NetEvent *eve = scope->find_event(path_tail.name)) {
	    bool decl_after_use = !(declared_pos(eve, flags) <= visibility_pos);
	    if (!enforce_net_var_declaration_order || !decl_after_use) {
		  pform_name_t path_head = path;
		  path_head.push_back(path_tail);
		  res->scope = scope;
		  res->eve = eve;
		  res->path_head = path_head;
		  if (warn_decl_after_use && decl_after_use) {
			cerr << li->get_fileline()
			     << ": warning: event `" << path_tail.name
			     << "` used before declaration." << endl;
			cerr << eve->get_fileline()
			     << ":        : the event is declared here." << endl;
			// suppress further warnings for this event
			eve->warned_use_pos(visibility_pos);
		  }
		  return scope_object_search_result_t::found;
	    } else if (!res->decl_after_use) {
		  res->decl_after_use = eve;
	    }
      }

      // Types and data objects share a namespace. Return a visible
      // type even when the caller requires a value so it cannot
      // incorrectly continue searching an outer scope.
      if (auto type_def = scope->lookup_typedef(
	    path_tail.name, visibility_pos)) {
	    pform_name_t path_head = path;
	    path_head.push_back(path_tail);
	    res->scope = scope;
	    res->type_def = type_def;
	    res->path_head = path_head;
	    return scope_object_search_result_t::found;
      }

      bool is_enum_name = false;
      unsigned int declaration_pos = UINT_MAX;
      const bool has_constant = scope->get_constant_lexical_pos(
	    path_tail.name, declaration_pos, is_enum_name);
      const bool constant_decl_after_use = has_constant &&
	    !(declaration_pos <= visibility_pos);

      // get_parameter() elaborates parameters on demand. Check declaration
      // visibility first so a later declaration cannot recursively elaborate
      // when strict ordering applies.
      const NetExpr*par =
	    enforce_parameter_declaration_order && constant_decl_after_use
	    ? nullptr : scope->get_parameter(des, path_tail.name, res->type);
      if (par) {
	    bool decl_after_use = !(declaration_pos <= visibility_pos);
	    if (!enforce_parameter_declaration_order || !decl_after_use) {
		  pform_name_t path_head = path;
		  path_head.push_back(path_tail);
		  res->scope = scope;
		  res->par_val = par;
		  res->path_head = path_head;
		  if (warn_decl_after_use && decl_after_use) {
			const char *kind = is_enum_name
			      ? "enum named constant" : "parameter";
			cerr << li->get_fileline()
			     << ": warning: " << kind << " `"
			     << path_tail.name
			     << "` used before declaration." << endl;
			cerr << par->get_fileline()
			     << ":        : the " << kind
			     << " is declared here." << endl;
			// suppress further warnings for this constant
			scope->set_constant_lexical_pos(
			      path_tail.name, visibility_pos);
		  }
		  return scope_object_search_result_t::found;
	    } else if (!res->decl_after_use) {
		  res->decl_after_use = par;
	    }
      }

      // Static items are just normal signals and are found above.
      if (scope->type() == NetScope::CLASS) {
	    const netclass_t *clsnet = scope->class_def();
	    int pidx = -1;
	    if (flags & SYMBOL_SEARCH_DIMENSION) {
		    // The property may not be elaborated yet. The base classes
		    // are searched after this one.
		  const auto &props = clsnet->pclass()->type->properties;
		  auto prop = props.find(path_tail.name);
		  if (prop != props.end() &&
		      prop->second.lexical_pos() <= visibility_pos) {
			res->scope = scope;
			return scope_object_search_result_t::found;
		  }
	    } else {
		  pidx = clsnet->property_idx_from_name(path_tail.name);
	    }
	    if (pidx >= 0) {
		  // This is a class property being accessed in a
		  // class method. Return `this` for the net and the
		  // property name for the path tail.
		  NetScope *scope_method =
			find_method_containing_scope(*li, start_scope);
		    // There is no object for a non-static property
		    // outside a method, or in a static method.
		  if (!scope_method || scope_method->is_static_method())
			return scope_object_search_result_t::not_found;
		  res->net = scope_method->find_signal(
			perm_string::literal(THIS_TOKEN));
		  ivl_assert(*li, res->net);
		  res->scope = scope;
		  ivl_assert(*li, path.empty());
		  res->path_head.push_back(name_component_t(
			perm_string::literal(THIS_TOKEN)));
		  res->path_tail.push_front(path_tail);
		  res->type = clsnet;
		  return scope_object_search_result_t::found;
	    }
      }

      // Finally check the rare case of a signal that hasn't
      // been elaborated yet.
      if (PWire *wire = scope->find_signal_placeholder(path_tail.name)) {
	    if (wire->lexical_pos() <= visibility_pos) {
		  if (flags & SYMBOL_SEARCH_NO_SIGNAL_ELABORATION) {
			// The signal still hides matching symbols in outer
			// scopes. Stop the lookup without elaborating it.
			return scope_object_search_result_t::failed;
		  }

		  NetNet *net = wire->elaborate_sig(des, scope);
		  if (!net)
			return scope_object_search_result_t::failed;
		  pform_name_t path_head = path;
		  path_head.push_back(path_tail);
		  res->scope = scope;
		  res->net = net;
		  res->type = net->net_type();
		  res->path_head = path_head;
		  return scope_object_search_result_t::found;
	    }
      }

      return scope_object_search_result_t::not_found;
}

static bool symbol_search_child_scope(
      const LineInfo *li, Design *des, NetScope *scope,
      NetScope *start_scope, const pform_name_t &path,
      const name_component_t &path_tail, struct symbol_search_results *res)
{
      // Could not find an object. Maybe this is a child scope name? If
      // so, evaluate the path components to find the exact scope this
      // refers to. This item might be:
      //     <scope>.s
      //     <scope>.s[n]
      // etc. The scope->child_byname tests if the name exists, and if
      // it does, the eval_path_component() evaluates any [n]
      // expressions to constants to generate an hname_t object for a
      // more complete scope name search. Note that the index
      // expressions for scope names must be constant.
      if (scope->child_byname(path_tail.name)) {
	    bool flag = false;
	    hname_t path_item = eval_path_component(
		  des, start_scope, path_tail, flag);
	    if (flag) {
		  cerr << li->get_fileline()
		       << ": XXXXX: Errors evaluating scope index" << endl;
	    } else if (NetScope *child = scope->child(path_item)) {
		  pform_name_t path_head = path;
		  path_head.push_back(path_tail);
		  res->scope = child;
		  res->path_head = path_head;
		  return true;
	    }
      }

      // The interface port may not be bound yet. For example, the parameters
      // are evaluated before the signals are elaborated.
      scope->bind_interface_port(des, path_tail.name, true);

      if (path_tail.index.empty()) {
	    if (const NetScope::interface_port_alias_t *alias =
		scope->find_interface_port_alias(path_tail.name)) {
		  pform_name_t path_head = path;
		  path_head.push_back(path_tail);
		  res->scope = alias->actual_scope;
		  res->path_head = path_head;
		  res->interface_alias_scope = scope;
		  res->interface_alias_name = path_tail.name;
		  res->interface_alias_target = alias->actual_scope;
		  res->interface_alias_modport = alias->modport;

		  if (debug_scopes || debug_elaborate) {
			cerr << li->get_fileline() << ": symbol_search: "
			     << "Interface alias " << path_tail.name
			     << " -> " << scope_path(alias->actual_scope)
			     << endl;
		  }

		  return true;
	    }
      } else if (scope->find_interface_port_alias_array(path_tail.name)) {
	    bool flag = false;
	    hname_t path_item = eval_path_component(
		  des, start_scope, path_tail, flag);
	    if (!flag && path_item.has_numbers() == 1) {
		  const NetScope::interface_port_alias_t *alias =
			scope->find_interface_port_alias_element(
			      path_tail.name, path_item.peek_number(0));
		  if (alias) {
			pform_name_t path_head = path;
			path_head.push_back(path_tail);
			res->scope = alias->actual_scope;
			res->path_head = path_head;
			res->interface_alias_scope = scope;
			res->interface_alias_name = path_tail.name;
			res->interface_alias_target = alias->actual_scope;
			res->interface_alias_modport = alias->modport;

			if (debug_scopes || debug_elaborate) {
			      cerr << li->get_fileline()
				   << ": symbol_search: Interface alias "
				   << path_tail.name << "["
				   << path_item.peek_number(0) << "]"
				   << " -> "
				   << scope_path(alias->actual_scope) << endl;
			}

			return true;
		  }
	    }
      }

      return false;
}

/*
 * Static properties are found as ordinary signals. Report an error if the
 * search found a local or protected property of the class that is not
 * accessible in the scope. Width testing and elaboration look up the same
 * reference, so use the key to report the error only once.
 */
static void check_static_property_access(const LineInfo *li, const void *key,
					 Design *des,
					 const netclass_t *class_type,
					 const NetScope *scope,
					 const struct symbol_search_results *res,
					 unsigned int flags)
{
      if (!res->net || (flags & SYMBOL_SEARCH_QUIET))
	    return;

      int pidx = class_type->property_idx_from_name(res->net->name());
      if (pidx < 0)
	    return;

      static std::set<const void*> reported;
      property_qualifier_t qual = class_type->get_prop_qual(pidx);
      const char*access = class_type->property_access_error(scope, pidx);
      if (qual.test_static() && access && reported.insert(key).second) {
	    cerr << li->get_fileline() << ": error: "
		 << access << " property " << class_type->get_prop_name(pidx)
		 << " is not accessible in this context."
		 << " (scope=" << scope_path(scope) << ")" << endl;
	    des->errors += 1;
      }
}

/*
 * Search for the hierarchical name. The path may have multiple components. If
 * that's the case, then recursively pull the path apart until we find the
 * first item in the path, look that up, and work our way up. In most cases,
 * the path will be a string of scopes, with an object at the end. But if we
 * find an object before the end, then the tail will have to be figured out by
 * the initial caller.
 */

static bool symbol_search_(const LineInfo *li, Design *des, NetScope *scope,
			   pform_name_t path, unsigned int lexical_pos,
			   unsigned int prefix_lexical_pos,
			   struct symbol_search_results *res,
			   NetScope *start_scope, bool scope_is_bound,
			   unsigned int flags)
{
      assert(scope);

      if (debug_elaborate) {
	    cerr << li->get_fileline() << ": symbol_search: "
		 << "scope: " << scope_path(scope) << endl;
	    cerr << li->get_fileline() << ": symbol_search: "
		 << "path: " << path << endl;
	    if (start_scope)
		  cerr << li->get_fileline() << ": symbol_search: "
		       << "start_scope: " << scope_path(start_scope) << endl;
      }

      assert(li);
      ivl_assert(*li, ! path.empty());
      name_component_t path_tail = path.back();
      path.pop_back();

      NetScope *unit_scope = start_scope->unit();
      bool searched_unit_scope = false;
      NetScope *instance_parent = nullptr;

      // If there are components ahead of the tail, symbol_search
      // recursively. Ideally, the result is a scope that we search
      // for the tail key, but there are other special cases as well.
      if (! path.empty()) {
	    const unsigned int prefix_flags =
		  flags & ~SYMBOL_SEARCH_ALLOW_FORWARD_REFERENCE;
	    bool flag = symbol_search_(li, des, scope, path,
				       prefix_lexical_pos,
				       prefix_lexical_pos, res,
				       start_scope, scope_is_bound, prefix_flags);
	    if (! flag)
		  return false;

	    if (res->net && res->path_tail.empty() && !res->path_head.empty()) {
		  name_component_t prefix_tail = res->path_head.back();
		  if (prefix_tail.index.empty() &&
		      res->scope->child_byname(prefix_tail.name)) {
			bool eval_flag = false;
			hname_t path_item = eval_path_component(des, start_scope,
								prefix_tail, eval_flag);
			if (eval_flag) {
			      cerr << li->get_fileline() << ": XXXXX: Errors evaluating scope index" << endl;
			} else if (NetScope*chld = res->scope->child(path_item)) {
			      if (chld->is_interface()) {
				    res->scope = chld;
				    res->net = 0;
				    res->type = 0;
			      }
			}
		  }
	    }

	    // The prefix is found to be something besides a scope. Put the
	    // tail into the path_tail of the result, and return success. The
	    // caller needs to deal with that tail bit. Note that the
	    // path_tail is a single item, but we might have been called
	    // recursively, so the complete tail will be built up as we unwind.
	    if (res->is_found() && !res->is_scope()) {
		  if (!path_tail.empty())
			res->path_tail.push_back(path_tail);
		  return true;
	    }

	    // The prefix is found to be a scope, so switch to that scope,
	    // bind the search to it to turn off upwards searches, and continue
	    // our search for the tail.
	    if (res->is_scope()) {
		  scope = res->scope;
		  scope_is_bound = true;

		  if (debug_scopes || debug_elaborate) {
			cerr << li->get_fileline() << ": symbol_search: "
			     << "Prefix scope " << scope_path(scope) << endl;
		  }

		  if (scope->is_auto() && !(flags & SYMBOL_SEARCH_QUIET)) {
			cerr << li->get_fileline() << ": error: Hierarchical "
			      "reference to automatically allocated item "
			      "`" << path_tail.name << "' in path `" << path << "'" << endl;
			des->errors += 1;
		  }

	    } else {
		  // Prefix is present, but is NOT a scope. Fail! Actually, this
		  // should not happen, since this is the "not found" case, and we
		  // should have returned already.
		  ivl_assert(*li, 0);
		  return false;
	    }
      }

      bool search_objects = true;

      // At this point, we've stripped right-most components until the search
      // found the scope part of the path, or there is no scope part of the
      // path. For example, if the path in was s1.s2.x, we found the scope
      // s1.s2, res->is_scope() is true, and path_tail is x. We look for x
      // now. The preceding code bound the search to that scope.
      //
      // If the input was x (without prefixes) then we don't know if x is a
      // scope or item. In this case, res->is_found() is false and we may need
      // to scan upwards to find the scope or item.
      while (scope) {
	    if (scope == unit_scope)
		  searched_unit_scope = true;

	    if (debug_scopes || debug_elaborate) {
		  cerr << li->get_fileline() << ": symbol_search: "
		       << "Looking for " << path_tail
		       << " in scope " << scope_path(scope)
		       << " scope_is_bound=" << scope_is_bound << endl;
	    }

	    // An explicit $unit:: prefix only disambiguates the name and does
	    // not allow forward references (LRM 3.12.1).
	    const unsigned int visibility_pos =
		  (!scope_is_bound || scope->is_unit()) ? lexical_pos : UINT_MAX;

            if (scope->genvar_tmp.str() && path_tail.name == scope->genvar_tmp)
                  return false;

	    // These items cannot be seen outside the bounding module where
	    // the search starts. But we continue searching up because scope
	    // names can match. For example:
	    //
	    //    module top;
	    //        int not_ok;
	    //        dut foo(...);
	    //    endmodule
	    //    module dut;
	    //        ... not_ok; // <-- Should NOT match.
	    //        ... top.not_ok; // Matches.
	    //    endmodule
	    if (search_objects) {
		  scope_object_search_result_t object_result =
			symbol_search_scope_objects(
			      li, des, scope, start_scope, path, path_tail,
			      visibility_pos, res, flags);
		  if (object_result == scope_object_search_result_t::found)
			return true;
		  if (object_result == scope_object_search_result_t::failed)
			return false;
	    }

	      // A scope hides a type too. Do not evaluate the index: the caller
	      // searches again and reports the errors in it.
	    if ((flags & SYMBOL_SEARCH_DIMENSION) &&
		scope->child_byname(path_tail.name)) {
		  res->scope = scope;
		  return true;
	    }

	    if (symbol_search_child_scope(
		      li, des, scope, start_scope, path, path_tail, res))
		  return true;

	    // An interface port hides the names in the enclosing scopes, even
	    // if it is not possible to bind it.
	    if (scope->is_interface_port(path_tail.name))
		  return false;

	    // The methods inherited from the base classes are also members of
	    // the class, so they hide the names in the enclosing scopes.
	    if (!scope_is_bound && scope->type() == NetScope::CLASS &&
		path_tail.index.empty() && !(flags & SYMBOL_SEARCH_DIMENSION)) {
		  const netclass_t *super = scope->class_def()->get_super();
		  NetScope *method = super
			? super->method_from_name(path_tail.name) : nullptr;
		  if (method) {
			path.push_back(path_tail);
			res->scope = method;
			res->path_head = path;
			return true;
		  }
	    }

	    // The same is true for the types, parameters, enum constants and
	    // static properties. The properties of an object were found above.
	    if (!scope_is_bound && scope->type() == NetScope::CLASS) {
		  for (const netclass_t *super = scope->class_def()->get_super();
		       super; super = super->get_super()) {
			NetScope *super_scope =
			      const_cast<NetScope*>(super->class_scope());
			scope_object_search_result_t object_result =
			      symbol_search_scope_objects(
				    li, des, super_scope, start_scope, path,
				    path_tail, UINT_MAX, res, flags);
			if (object_result == scope_object_search_result_t::failed)
			      return false;
			if (object_result == scope_object_search_result_t::found) {
			      check_static_property_access(
				    li, li, des, super, start_scope, res, flags);
			      return true;
			}
			// The methods for the name in a dimension, also if the
			// name has an index.
			if ((flags & SYMBOL_SEARCH_DIMENSION) &&
			    super_scope->child_byname(path_tail.name)) {
			      res->scope = super_scope;
			      return true;
			}
		  }
	    }

	      // Instance scopes were checked above. Gates and UDPs do not
	      // introduce scopes, but hide outer names after their declarations.
	    if (search_objects &&
		  scope->gate_name_is_visible(path_tail.name, visibility_pos)) {
		  return false;
	    }

	    // Don't scan up if the search is bound to the current scope.
	    if (scope_is_bound)
		  break;

	    // Imports are not visible through hierachical names
	    if (auto import_scope = scope->find_import(
		      des, path_tail.name, lexical_pos)) {
		    // The import binds the name to the returned package. Continue
		    // with the search bound to it, since lexical positions are
		    // unit-local.
		  scope = import_scope;
		  scope_is_bound = true;
		  continue;
	    }

	    // Special case: We can match the module name of a parent
	    // module. That means if the current scope is a module of type
	    // "mod", then "mod" matches the current scope. This is fairly
	    // obscure, but looks like this:
	    //
	    //  module foo;
	    //    reg x;
	    //    ... foo.x; // This matches x in myself.
	    //  endmodule
	    //
	    // This feature recurses, so code in subscopes of foo can refer to
	    // foo by the name "foo" as well. In general, anything within
	    // "foo" can use the name "foo" to reference it.
	    // A module definition name refers to this instance, not an array.
	    if (scope->type() == NetScope::MODULE &&
		  scope->module_name() == path_tail.name &&
		  path_tail.index.empty()) {
		  path.push_back(path_tail);
		  res->scope = scope;
		  res->path_head = path;
		  return true;
	    }

	    // Lookup leaves a design unit through its lexical parent, the
	    // compilation-unit scope, before continuing up the instance hierarchy
	    // (LRM 3.12.1).
	    const bool is_design_unit =
		  (scope->type() == NetScope::MODULE && !scope->nested_module())
		  || scope->type() == NetScope::PACKAGE;
	    if (!searched_unit_scope && is_design_unit &&
		unit_scope && scope != unit_scope) {
		  instance_parent = scope->parent();
		  scope = unit_scope;
		  searched_unit_scope = true;
		  search_objects = true;
		  continue;
	    }

	    // If there is no prefix, then we are free to scan upwards looking
	    // for a scope name. Note that only scopes can be searched for up
	    // past module boundaries. Stop searching for objects after leaving
	    // the module, but continue searching for matching scope names.
	    if (scope->type()==NetScope::MODULE && !scope->nested_module())
		  search_objects = false;

	    scope = scope->parent();

	    if (scope == nullptr && instance_parent) {
		  scope = instance_parent;
		  instance_parent = nullptr;
		  search_objects = false;
	    }

	    // Last chance - try the compilation unit. Note that modules may
	    // reference nets/variables in the compilation unit, even if they
	    // cannot reference variables in containing scope.
	    //
	    //    int ok = 1;
	    //    module top;
	    //        int not_ok = 2;
	    //        dut foo();
	    //    endmodule
	    //
	    //    module dut;
	    //        ... = ok; // This reference is OK
	    //        ... = not_ok; // This reference is NOT OK.
	    //    endmodule
	    if (scope == nullptr && !searched_unit_scope) {
		  scope = unit_scope;
		  searched_unit_scope = true;
		  search_objects = true;
	    }
      }


      // Last chance: this is a single name, so it might be the name
      // of a root scope. Ask the design if this is a root
      // scope. This is only possible if the search is not already bound.
      // Root modules are not instance arrays and cannot have an index.
      if (!scope_is_bound && path_tail.index.empty()) {
	    hname_t path_item (path_tail.name);
	    scope = des->find_scope(path_item);
	    if (scope) {
		  path.push_back(path_tail);
		  res->scope = scope;
		  res->path_head = path;
		  return true;
	    }
      }

      return false;
}

bool symbol_search(const LineInfo *li, Design *des, NetScope *scope,
		   const pform_name_t &path, unsigned int lexical_pos,
		   struct symbol_search_results *res, unsigned int flags)
{
      const bool allow_forward_reference =
	    flags & SYMBOL_SEARCH_ALLOW_FORWARD_REFERENCE;
      const unsigned int terminal_lexical_pos = allow_forward_reference
	    ? UINT_MAX : lexical_pos;
      return symbol_search_(li, des, scope, path, terminal_lexical_pos,
			    lexical_pos,
			    res, scope, false, flags);
}

bool symbol_search(const LineInfo *li, Design *des, NetScope *scope,
		   const pform_scoped_name_t &path, unsigned int lexical_pos,
		   struct symbol_search_results *res, unsigned int flags)
{
      NetScope *search_scope = scope;
      bool scope_is_bound = false;
      const netclass_t *class_type = nullptr;

      if (path.package) {
	    search_scope = des->find_package(path.package->pscope_name());
	    if (!search_scope)
		  return false;
	    scope_is_bound = true;
      } else if (path.class_scope) {
	      // The scope is looked up each time the name is, so report
	      // a bad scope only once.
	    static std::set<const data_type_t*> bad_scopes;
	    if (bad_scopes.count(path.class_scope.get()))
		  return false;
	    ivl_type_t type = path.class_scope->elaborate_type(des, scope);
	    class_type = dynamic_cast<const netclass_t*>(type);
	    if (!class_type) {
		  bad_scopes.insert(path.class_scope.get());
		  if (type)
			cerr << li->get_fileline() << ": error: `"
			     << *path.class_scope << "` is not a class, so "
			     << "it can not be used as a scope." << endl;
		  des->errors += 1;
		  return false;
	    }
	    search_scope = const_cast<NetScope*>(class_type->class_scope());
	    scope_is_bound = true;
      }

      const bool allow_forward_reference =
	    flags & SYMBOL_SEARCH_ALLOW_FORWARD_REFERENCE;
      const unsigned int terminal_lexical_pos = allow_forward_reference
	    ? UINT_MAX : lexical_pos;
      bool found = symbol_search_(li, des, search_scope, path.name,
				  terminal_lexical_pos, lexical_pos, res,
				  search_scope, scope_is_bound, flags);

	// A class scope also names the members inherited from the base
	// classes.
      while (!found && class_type && (class_type = class_type->get_super())) {
	    search_scope = const_cast<NetScope*>(class_type->class_scope());
	    found = symbol_search_(li, des, search_scope, path.name,
				   terminal_lexical_pos, lexical_pos, res,
				   search_scope, scope_is_bound, flags);
      }

	// Check access from the caller's scope, even for an inherited property.
      if (found && class_type && res->scope == search_scope)
	    check_static_property_access(li, path.class_scope.get(), des,
					 class_type, scope, res, flags);
      return found;
}

bool check_interface_modport_access(const LineInfo *li, Design *des,
				    const symbol_search_results &res,
				    bool is_write)
{
      if (!res.through_interface_alias() || !res.interface_alias_modport || !res.net)
	    return true;

      const PModport *modport = res.interface_alias_modport;
      perm_string member = res.net->name();
      map<perm_string,PModport::simple_port_t>::const_iterator cur =
	    modport->simple_ports.find(member);

      if (cur == modport->simple_ports.end()) {
	    cerr << li->get_fileline() << ": error: Interface member `"
		 << member << "' is not listed in modport `"
		 << modport->name() << "'." << endl;
	    des->errors += 1;
	    return false;
      }

      if (is_write && cur->second.first == NetNet::PINPUT) {
	    cerr << li->get_fileline() << ": error: Cannot assign to input "
		    "modport member `" << member << "' through interface port `"
		 << res.interface_alias_name << "'." << endl;
	    des->errors += 1;
	    return false;
      }

      return true;
}
