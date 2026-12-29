#ifndef IVL_PExpr_H
#define IVL_PExpr_H
/*
 * Copyright (c) 1998-2026 Stephen Williams <steve@icarus.com>
 * Copyright CERN 2013 / Stephen Williams (steve@icarus.com)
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

# include  <string>
# include  <vector>
# include  <valarray>
# include  <memory>
# include  "netlist.h"
# include  "verinum.h"
# include  "LineInfo.h"
# include  "pform_types.h"

class Design;
class Module;
class LexicalScope;
class NetNet;
class NetExpr;
class NetScope;
class PPackage;
class netsarray_t;
struct symbol_search_results;
class netassoc_t;
class netclass_t;
class netenum_t;

/*
 * The PExpr class hierarchy supports the description of
 * expressions. The parser can generate expression objects from the
 * source, possibly reducing things that it knows how to reduce.
 */

class PExpr : public LineInfo {

    public:
	// Mode values used by test_width() (see below for description).
      enum width_mode_t { SIZED, UNSIZED, EXPAND, LOSSLESS, UPSIZE };

      enum class type_elaboration_context_t {
	    DEFAULT,
	    CAST_TARGET,
	    REQUIRED_TYPE
      };

        // Flag values that can be passed to elaborate_expr().
      static const unsigned NO_FLAGS     = 0x0;
      static const unsigned NEED_CONST   = 0x1;
      static const unsigned SYS_TASK_ARG = 0x2;
      static const unsigned ANNOTATABLE  = 0x4;
      static const unsigned WHOLE_VARIABLE = 0x8;

	// Convert width mode to human-readable form.
      static const char*width_mode_name(width_mode_t mode);

      PExpr();
      virtual ~PExpr() override;

      virtual void dump(std::ostream&) const;

        // This method tests whether the expression contains any identifiers
        // that have not been previously declared in the specified scope or
        // in any containing scope. Any such identifiers are added to the
        // specified scope as scalar nets of the specified type.
        //
        // This operation must be performed by the parser, to ensure that
        // subsequent declarations do not affect the decision to create an
        // implicit net.
      virtual void declare_implicit_nets(LexicalScope*scope, NetNet::Type type);

        // This method tests whether the expression contains any
        // references to automatically allocated variables.
      virtual bool has_aa_term(Design*des, NetScope*scope) const;

	// This method tests the type and width that the expression wants
	// to be. It should be called before elaborating an expression to
	// figure out the type and width of the expression. It also figures
	// out the minimum width that can be used to evaluate the expression
	// without changing the result. This allows the expression width to
	// be pruned when not all bits of the result are used.
	//
	// Normally mode should be initialized to SIZED before starting to
	// test the width of an expression. In SIZED mode the expression
	// width will be calculated strictly according to the IEEE standard
	// rules for expression width.
	//
	// If the expression is found to contain an unsized literal number
	// and gn_strict_expr_width_flag is set, mode will be changed to
	// UNSIZED. In UNSIZED mode the expression width will be calculated
	// exactly as in SIZED mode - the change in mode simply flags that
	// the expression contains an unsized numbers.
	//
	// If the expression is found to contain an unsized literal number
	// and gn_strict_expr_width_flag is not set, mode will be changed
	// to LOSSLESS. In LOSSLESS mode the expression width will be
	// calculated as the minimum width necessary to avoid arithmetic
	// overflow or underflow.
	//
	// Once in LOSSLESS mode, if the expression is found to contain
	// an operation that coerces a vector operand to a different type
	// (signed <-> unsigned), mode will be changed to UPSIZE. UPSIZE
	// mode is the same as LOSSLESS, except that the final expression
	// width will be forced to be at least integer_width. This is
	// necessary to ensure compatibility with the IEEE standard, which
	// requires unsized numbers to be treated as having the same width
	// as an integer. The lossless width calculation is inadequate in
	// this case because coercing an operand to a different type means
	// that the expression no longer obeys the normal rules of arithmetic.
	//
	// If mode is initialized to EXPAND instead of SIZED, the expression
	// width will be calculated as the minimum width necessary to avoid
	// arithmetic overflow or underflow, even if it contains no unsized
	// literals. mode will be changed LOSSLESS or UPSIZE as described
	// above. This supports a non-standard mode of expression width
	// calculation.
	//
	// When the final value of mode is UPSIZE, the width returned by
	// this method is the calculated lossless width, but the width
	// returned by a subsequent call to the expr_width method will be
	// the final expression width.
      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode);

	// Return true if this expression represents a type in this scope. This
	// may cache lookup state for a subsequent elaborate_type() call.
      virtual bool test_type(Design *des, NetScope *scope);

	// Elaborate this expression as a type in a specific context. Return
	// null if the expression is not a type or elaboration fails.
      virtual ivl_type_t elaborate_type(
		Design *des, NetScope *scope,
		type_elaboration_context_t context =
		      type_elaboration_context_t::DEFAULT) const;

	// After the test_width method is complete, these methods
	// return valid results.
      ivl_variable_type_t expr_type() const { return expr_type_; }
      unsigned expr_width() const           { return expr_width_; }
      unsigned min_width() const            { return min_width_; }
      bool has_sign() const                 { return signed_flag_; }

        // This method allows the expression type (signed/unsigned)
        // to be propagated down to any context-dependant operands.
      void cast_signed(bool flag) { signed_flag_ = flag; }

	// This is the more generic form of the elaborate_expr method
	// below. The plan is to replace the simpler elaborate_expr
	// method with this version, which can handle more advanced
	// types. But for now, this is only implemented in special cases.
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const;

	// Procedural elaboration of the expression. The expr_width is
	// the required width of the expression.
	//
	// The sys_task_arg flag is true if expressions are allowed to
	// be incomplete.
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     unsigned expr_wid,
                                     unsigned flags) const;

	// This method elaborates the expression as gates, but
	// restricted for use as l-values of continuous assignments.
      virtual NetNet* elaborate_lnet(Design*des, NetScope*scope,
                                     bool var_allowed_in_sv) const;

	// This is similar to elaborate_lnet, except that the
	// expression is evaluated to be bi-directional. This is
	// useful for arguments to inout ports of module instances and
	// ports of tran primitives.
      virtual NetNet* elaborate_bi_net(Design*des, NetScope*scope,
                                       bool var_allowed_in_sv) const;

	// Expressions that can be in the l-value of procedural
	// assignments can be elaborated with this method. If the
	// is_cassign or is_force flags are true, then the set of
	// valid l-value types is slightly modified to accommodate
	// the Verilog procedural continuous assignment statements.
      virtual NetAssign_* elaborate_lval(Design*des,
					 NetScope*scope,
					 bool is_cassign,
					 bool is_force,
					 bool is_init = false) const;

	// This method returns true if the expression represents a
        // structural net that can have multiple drivers. This is
        // used to test whether an input port connection can be
        // collapsed to a single wire.
      virtual bool is_collapsible_net(Design*des, NetScope*scope,
                                      NetNet::PortType port_type) const;

    protected:
      unsigned fix_width_(width_mode_t mode);

	// The derived class test_width methods should fill these in.
      ivl_variable_type_t expr_type_;
      unsigned expr_width_;
      unsigned min_width_;
      bool signed_flag_;

    private: // not implemented
      PExpr(const PExpr&);
      PExpr& operator= (const PExpr&);
};

std::ostream& operator << (std::ostream&, const PExpr&);

/*
 * An item of a keyed assignment pattern, `key : value`. The key is null for
 * a `default : value` item.
 */
struct pattern_item_t {
      PExpr*key;
      PExpr*value;
};

class PEAssignPattern : public PExpr {
    public:
      explicit PEAssignPattern();
      explicit PEAssignPattern(const std::list<PExpr*>&p);
      explicit PEAssignPattern(const std::list<pattern_item_t>&p);
	// A replication pattern, `'{r{p}}`, where the items p are repeated r times.
      PEAssignPattern(PExpr*r, const std::list<PExpr*>&p);
      ~PEAssignPattern() override;

	// The type of a typed pattern, `type'{...}`. The pattern is then
	// self-determined and has that type.
      void set_type(PExpr*type) { type_.reset(type); }

      void dump(std::ostream&) const override;

      virtual bool has_aa_term(Design*des, NetScope*scope) const override;

      virtual unsigned test_width(Design*des, NetScope*scope, width_mode_t&mode) override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     unsigned expr_wid,
                                     unsigned flags) const override;
    private:
      bool is_keyed_() const { return !keyed_.empty() || default_; }
	// Elaborate the type of a typed pattern. Return nullptr after
	// reporting an error.
      ivl_type_t elaborate_pattern_type_(Design *des, NetScope *scope) const;
	// Repeat the items of a replication pattern. Return false after
	// reporting an error.
      bool expand_repeat_(Design *des, NetScope *scope, size_t limit,
			  std::vector<PExpr*> &items) const;
	// Map a keyed pattern onto the positional list of items for an array
	// dimension or a struct. Return false after reporting an error.
      bool expand_keyed_array_(Design *des, NetScope *scope,
			       const netrange_t &range,
			       std::vector<PExpr*> &items) const;
      bool expand_keyed_struct_(Design *des, const netstruct_t *struct_type,
				std::vector<PExpr*> &items) const;
      NetExpr* elaborate_expr_packed_(Design *des, NetScope *scope,
				      ivl_variable_type_t base_type,
				      unsigned int width,
				      const netranges_t &dims,
				      unsigned int cur_dim,
				      bool need_const) const;
      NetExpr* elaborate_expr_struct_(Design *des, NetScope *scope,
				      const netstruct_t *struct_type,
				      bool need_const) const;
      NetExpr* elaborate_expr_array_(Design *des, NetScope *scope,
				     const netarray_t *array_type,
				     const std::vector<PExpr*> &parms,
				     bool need_const, bool up) const;
      NetExpr* elaborate_expr_uarray_(Design *des, NetScope *scope,
				      const netuarray_t *uarray_type,
				      const netranges_t &dims,
				      unsigned int cur_dim,
				      bool need_const) const;

    private:
      std::unique_ptr<PExpr> type_;
      std::vector<PExpr*>parms_;
      PExpr*repeat_ = nullptr;
      std::vector<pattern_item_t>keyed_;
      PExpr*default_ = nullptr;
	// Set for the default-only pattern made for a struct member, where
	// the default is applied to the elements of the member.
      bool recurse_default_ = false;
};

class PEConcat : public PExpr {

    public:
      explicit PEConcat(const std::list<PExpr*>&p, PExpr*r =0);
      ~PEConcat() override;

      virtual void dump(std::ostream&) const override;

      virtual void declare_implicit_nets(LexicalScope*scope, NetNet::Type type) override;

      virtual bool has_aa_term(Design*des, NetScope*scope) const override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      virtual NetNet* elaborate_lnet(Design*des, NetScope*scope,
                                     bool var_allowed_in_sv) const override;
      virtual NetNet* elaborate_bi_net(Design*des, NetScope*scope,
                                       bool var_allowed_in_sv) const override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
				     unsigned expr_wid,
                                     unsigned flags) const override;
      virtual NetAssign_* elaborate_lval(Design*des,
					 NetScope*scope,
					 bool is_cassign,
					 bool is_force,
					 bool is_init = false) const override;
      virtual bool is_collapsible_net(Design*des, NetScope*scope,
                                      NetNet::PortType port_type) const override;

	// The operands and the repeat count (null if none) of the concatenation.
      const std::vector<PExpr*>& items() const { return parms_; }
      PExpr* repeat() const { return repeat_; }
    private:
      NetNet* elaborate_lnet_common_(Design*des, NetScope*scope,
				     bool bidirectional_flag,
				     bool var_allowed_in_sv) const;
    private:
      std::vector<PExpr*>parms_;
      std::valarray<width_mode_t>width_modes_;

      PExpr*repeat_;
      NetScope*tested_scope_;
      unsigned repeat_count_;
};

/*
 * A SystemVerilog streaming concatenation, `{>>{a, b}}` or
 * `{<<slice{a, b}}` (IEEE1800-2017: 11.4.14). The operands are packed
 * left to right into a stream of bits. The << operator then cuts the
 * stream into slices, starting with the right-most bit, and reverses the
 * order of the slices. The slice size is a constant expression or a type
 * and defaults to 1.
 */
class PEStreamingConcat : public PExpr {

    public:
      PEStreamingConcat(bool reverse, PExpr*slice, const std::list<PExpr*>&p);
      ~PEStreamingConcat() override = default;

      void dump(std::ostream&) const override;

      bool has_aa_term(Design*des, NetScope*scope) const override;

      unsigned test_width(Design*des, NetScope*scope,
			  width_mode_t&mode) override;

      NetExpr*elaborate_expr(Design*des, NetScope*scope,
			     ivl_type_t type, unsigned flags) const override;
      NetExpr*elaborate_expr(Design*des, NetScope*scope,
			     unsigned expr_wid, unsigned flags) const override;

	// A streaming concatenation is not an operand like any other. It
	// can only be the source of an assignment, the operand of a cast
	// or an operand of another streaming concatenation, and these
	// methods elaborate it for those places.

	// The stream as the source of an assignment to a packed target that
	// is lv_width bits wide.
      NetExpr*elaborate_rval(Design*des, NetScope*scope,
			     unsigned lv_width, unsigned flags) const;
	// The stream as the operand of a cast to the given type.
      NetExpr*elaborate_cast(Design*des, NetScope*scope,
			     ivl_type_t type, unsigned flags) const;

	// Unpacking a stream into the target of an assignment is not
	// supported yet. These report that.
      NetNet*elaborate_lnet(Design*des, NetScope*scope,
			    bool var_allowed_in_sv) const override;
      NetAssign_*elaborate_lval(Design*des, NetScope*scope,
				bool is_cassign, bool is_force,
				bool is_init = false) const override;

    private:
	// The stream itself, as wide as its operands together.
      NetExpr*elaborate_stream_(Design*des, NetScope*scope,
				unsigned flags) const;
      NetExpr*elaborate_operand_(Design*des, NetScope*scope,
				 PExpr*parm, unsigned flags) const;
      bool elaborate_slice_size_(Design*des, NetScope*scope,
				 unsigned long&size) const;
      bool reverse_slices_(Design*des, std::vector<NetExpr*>&items,
			   unsigned long width, unsigned long size) const;

      bool reverse_;
      std::unique_ptr<PExpr> slice_;
      std::vector<PExpr*>parms_;
};

/*
 * Event expressions are expressions that can be combined with the
 * event "or" operator. These include "posedge foo" and similar, and
 * also include named events. "edge" events are associated with an
 * expression, whereas named events simply have a name, which
 * represents an event variable.
 */
class PEEvent : public PExpr {

    public:
      enum edge_t {ANYEDGE, POSEDGE, NEGEDGE, EDGE, POSITIVE};

	// Use this constructor to create events based on edges or levels.
      PEEvent(edge_t t, PExpr*e);

      ~PEEvent() override;

      edge_t type() const;
      PExpr* expr() const;

	// The condition of an "iff" qualifier (IEEE 1800 9.4.2.3), or
	// nullptr if the event is not qualified.
      void set_iff(PExpr*cond);
      PExpr* iff() const;

      virtual void dump(std::ostream&) const override;

      virtual bool has_aa_term(Design*des, NetScope*scope) const override;

    private:
      edge_t type_;
      PExpr *expr_;
      PExpr *iff_;
};

/*
 * This holds a floating point constant in the source.
 */
class PEFNumber : public PExpr {

    public:
      explicit PEFNumber(verireal*vp);
      ~PEFNumber() override;

      const verireal& value() const;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
				     ivl_type_t type, unsigned flags) const override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
				     unsigned expr_wid,
                                     unsigned flags) const override;

      virtual void dump(std::ostream&) const override;

    private:
      verireal*value_;
};

class PEIdent : public PExpr {

    public:
      explicit PEIdent(perm_string, unsigned lexical_pos, bool no_implicit_sig=false);
      explicit PEIdent(const pform_scoped_name_t&name);
      explicit PEIdent(const pform_name_t&, unsigned lexical_pos,
		       bool no_implicit_sig = false);
      ~PEIdent() override;

	// Add another name to the string of hierarchy that is the
	// current identifier.
      void append_name(perm_string);

      virtual void dump(std::ostream&) const override;

      virtual void declare_implicit_nets(LexicalScope*scope, NetNet::Type type) override;

      virtual bool has_aa_term(Design*des, NetScope*scope) const override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

	// Test if this identifier is a member of an interface that is
	// accessed through a virtual interface. If it is, elaborate
	// the handle and get the member (nil if there are errors).
      bool elaborate_vif_member(Design*des, NetScope*scope,
				NetExpr*&handle, NetNet*&member,
				NetEvent**event =nullptr) const;
	// Elaborate the select of a member that is written through a
	// virtual interface: the offset (nil for the whole member) and
	// the width of the part. Return false if there are errors.
      bool elaborate_vif_lval_select(Design*des, NetScope*scope,
				     NetNet*member, NetExpr*&offset,
				     unsigned&wid) const;
	// While this is set, the reads of members through virtual
	// interfaces are listed in it.
      static std::vector<NetESFunc*>*vif_loads;

	// Identifiers are allowed (with restrictions) is assign l-values.
      virtual NetNet* elaborate_lnet(Design*des, NetScope*scope, bool var_allowed_in_sv) const override;

      virtual NetNet* elaborate_bi_net(Design*des, NetScope*scope, bool var_allowed_in_sv) const override;

	// Identifiers are also allowed as procedural assignment l-values.
      virtual NetAssign_* elaborate_lval(Design*des,
					 NetScope*scope,
					 bool is_cassign,
					 bool is_force,
					 bool is_init = false) const override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;
      bool test_type(Design *des, NetScope *scope) override;
      ivl_type_t elaborate_type(
		Design *des, NetScope *scope,
		type_elaboration_context_t context =
		      type_elaboration_context_t::DEFAULT) const override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
				     unsigned expr_wid,
                                     unsigned flags) const override;

	// Elaborate the PEIdent as a port to a module. This method
	// only applies to Ident expressions.
      NetNet* elaborate_subport(Design*des, NetScope*sc) const;

	// Elaborate the identifier allowing for unpacked arrays. This
	// method only applies to Ident expressions because only Ident
	// expressions can can be unpacked arrays.
      NetNet* elaborate_unpacked_net(Design*des, NetScope*sc) const;

	// Elaborate a reference to the complete variable without applying an
	// expression width context.
      std::unique_ptr<NetExpr> elaborate_variable(Design*des,
					  NetScope*scope);

      virtual bool is_collapsible_net(Design*des, NetScope*scope,
                                      NetNet::PortType port_type) const override;

      const pform_scoped_name_t& path() const { return path_; }

	// True if the name is the declaration of a class, and not a
	// typedef of one.
      bool names_class_declaration(Design *des, NetScope *scope) const;

    private:
      // Type testing and elaboration normally happen as a pair. Preserve the
      // lookup result between them, but only reuse it in the same scope.
      struct type_lookup_t {
            const NetScope *lookup_scope = nullptr;
            NetScope *declaration_scope = nullptr;
            typedef_t *type_def = nullptr;
            bool valid = false;
      };

      pform_scoped_name_t path_;
      bool no_implicit_sig_;
      type_lookup_t type_lookup_;

	bool find_type_(Design *des, NetScope *scope,
			struct symbol_search_results &search_results,
			bool strict_declaration_order) const;

	// Common functions to calculate parts of part/bit
	// selects. These methods return true if the expressions
	// elaborate/calculate, or false if there is some sort of
	// source error.

      bool calculate_bits_(Design*, NetScope*, long&msb, bool&defined) const;

	// The calculate_parts_ method calculates the range
	// expressions of a part select for the current object. The
	// part select expressions are elaborated and evaluated, and
	// the values written to the msb/lsb arguments. If there are
	// invalid bits (xz) in either expression, then the defined
	// flag is set to *false*.
      void calculate_parts_(Design*, NetScope*, long&msb, long&lsb, bool&defined) const;
      NetExpr* calculate_up_do_base_(Design*, NetScope*, bool need_const) const;

      bool calculate_up_do_width_(Design*, NetScope*, unsigned long&wid) const;

	// Calculate the base and the width of the select that the
	// indices make from a value of a packed type. The base is nil
	// if the select is undefined or out of range. The indices are
	// the indices of the path tail, unless they are all bit selects.
      bool calculate_packed_select_(Design*, NetScope*, ivl_type_t type,
				    const std::list<index_component_t>&indices,
				    NetExpr*&base, unsigned long&wid) const;

	// Calculate the part that the members of packed structs select
	// from a value of a packed type. The path starts with the
	// component that names the value.
      struct packed_part_t {
	      // The offset of the part, nil if it is undefined or out
	      // of range.
	    NetExpr*base = nullptr;
	    unsigned long wid = 0;
	    ivl_type_t type = nullptr;
	      // False if the part is only some of the bits of the type.
	    bool whole = true;
      };
      bool calculate_packed_member_(Design*, NetScope*, ivl_type_t type,
				    const pform_name_t&path,
				    packed_part_t&part) const;

	// Evaluate the prefix indices. All but the final index in a
	// chain of indices must be a single value and must evaluate
	// to constants at compile time. For example:
	//    [x]          - OK
	//    [1][2][x]    - OK
	//    [1][x:y]     - OK
	//    [2:0][x]     - BAD
	//    [y][x]       - BAD
	// Leave the last index for special handling.
      bool calculate_packed_indices_(Design*des, NetScope*scope, const NetNet*net,
				     std::list<long>&prefix_indices) const;

    private:

      void report_mixed_assignment_conflict_(const char*category) const;

      NetAssign_ *elaborate_lval_array_(Design *des, NetScope *scope,
				        bool is_force, NetNet *reg) const;
      NetAssign_ *elaborate_lval_var_(Design *des, NetScope *scope,
				      bool is_force, bool is_cassign,
				      NetNet *reg, ivl_type_t data_type,
				      pform_name_t base_path,
				      pform_name_t member_path) const;
      NetAssign_*elaborate_lval_net_word_(Design*, NetScope*, NetNet*,
				          pform_name_t base_path,
					  bool need_const_idx, bool is_force) const;
      bool elaborate_lval_net_bit_(Design*, NetScope*, NetAssign_*,
				   bool need_const_idx, bool is_force) const;
      bool elaborate_lval_net_part_(Design*, NetScope*, NetAssign_*,
				    bool is_force) const;
      bool elaborate_lval_net_idx_(Design*, NetScope*, NetAssign_*,
                                   index_component_t::ctype_t,
				   bool need_const_idx, bool is_force) const;
      NetAssign_*elaborate_lval_net_class_member_(Design*, NetScope*,
						   bool is_force,
						   bool is_cassign,
						   const netclass_t *class_type,
						   NetAssign_*,
						   pform_name_t) const;
      NetAssign_*elaborate_lval_packed_member_(Design*, NetScope*,
					       NetAssign_*, ivl_type_t type,
					       const pform_name_t&path) const;
      bool elaborate_lval_net_packed_member_(Design*, NetScope*,
					     NetAssign_*,
					     pform_name_t member_path, bool is_force) const;
      bool elaborate_lval_darray_bit_(Design*, NetScope*,
				      NetAssign_*, bool is_force) const;

    private:
      NetExpr* elaborate_expr_(Design *des, NetScope *scope,
			      unsigned expr_wid, unsigned flags) const;

      NetExpr*elaborate_expr_param_or_specparam_(Design*des,
						 NetScope*scope,
						 const NetExpr*par,
						 NetScope*found_in,
						 ivl_type_t par_type,
						 unsigned expr_wid,
						 unsigned flags) const;
      NetExpr*elaborate_expr_param_(Design*des,
				    NetScope*scope,
				    const NetExpr*par,
				    const NetScope*found_in,
				    ivl_type_t par_type,
				    unsigned expr_wid,
                                    unsigned flags) const;
      NetExpr*elaborate_expr_param_member_(Design*des,
					   NetScope*scope,
					   const symbol_search_results&sr,
					   bool need_const) const;
      NetExpr*elaborate_expr_param_bit_(Design*des,
					NetScope*scope,
					const NetExpr*par,
					const NetScope*found_in,
					ivl_type_t par_type,
					const name_component_t&name_tail,
                                        bool need_const) const;
      NetExpr*elaborate_expr_param_part_(Design*des,
					 NetScope*scope,
					 const NetExpr*par,
					 const NetScope*found_in,
					 ivl_type_t par_type,
				         unsigned expr_wid) const;
      NetExpr*elaborate_expr_param_idx_up_do_(Design*des,
					      NetScope*scope,
					      const NetExpr*par,
					      const NetScope*found_in,
					      ivl_type_t par_type,
					      bool up, bool need_const) const;
      NetExpr*elaborate_expr_param_slice_(const NetEConst*par_ex,
					  const NetScope*found_in,
					  long msb0, long lsb0,
					  unsigned long elem_w,
					  bool packed_layout,
					  NetExpr*sel,
					  perm_string name,
					  long slice_off =0) const;
      NetExpr*elaborate_expr_param_uarray_(Design*des,
					   NetScope*scope,
					   const NetEConst*par_ex,
					   const NetScope*found_in,
					   const netsarray_t*par_arr,
					   const name_component_t&name_tail,
					   bool need_const) const;
      NetExpr*elaborate_expr_net(Design*des,
				 NetScope*scope,
				 NetNet*net,
				 NetScope*found,
				 unsigned expr_wid,
				 unsigned flags) const;
      NetExpr*elaborate_expr_net_word_(Design*des,
				       NetScope*scope,
				       NetNet*net,
				       NetScope*found,
				       unsigned expr_wid,
				       unsigned flags) const;
      NetExpr*elaborate_expr_net_part_(Design*des,
				       NetScope*scope,
				       NetESignal*net,
				       NetScope*found,
				       unsigned expr_wid) const;
      NetExpr*elaborate_expr_net_idx_up_do_(Design*des,
					    NetScope*scope,
					    NetESignal*net,
					    NetScope*found,
					    bool up, bool need_const) const;
      NetExpr*elaborate_expr_net_bit_(Design*des,
				      NetScope*scope,
				      NetESignal*net,
				      NetScope*found,
                                      bool need_const) const;
      NetExpr*elaborate_expr_net_bit_last_(Design*des,
					   NetScope*scope,
					   NetESignal*net,
					   NetScope*found,
					   bool need_const) const;

      NetExpr *elaborate_expr_class_field_(Design*des, NetScope*scope,
					   const symbol_search_results &sr,
					   unsigned expr_wid,
					   unsigned flags) const;
      NetExpr *elaborate_vif_handle_path_(Design*des, NetScope*scope,
					  const symbol_search_results &sr,
					  unsigned expr_wid,
					  unsigned flags) const;

      NetExpr *elaborate_expr_vif_member_(Design*des, NetScope*scope,
					  unsigned expr_wid, unsigned flags,
					  bool&vif_flag) const;

      unsigned test_width_parameter_(const NetExpr *par, width_mode_t&mode);

      ivl_type_t resolve_type_(Design *des, const symbol_search_results &sr,
			       unsigned int &index_depth) const;

    private:
      NetNet* elaborate_lnet_common_(Design*des, NetScope*scope,
				     bool bidirectional_flag,
				     bool var_allowed_in_sv) const;

      bool elaborate_lnet_packed_member_(Design*des, NetScope*scope,
					 const NetNet*sig,
					 const pform_name_t&base_path,
					 const pform_name_t&member_path,
					 unsigned&midx, unsigned&lidx) const;

      bool eval_part_select_(Design*des, NetScope*scope, const NetNet*sig,
			     long&midx, long&lidx) const;
};

class PENewArray : public PExpr {

    public:
      explicit PENewArray (PExpr*s, PExpr*i);
      ~PENewArray() override;

      virtual void dump(std::ostream&) const override;
      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
				     unsigned expr_wid,
                                     unsigned flags) const override;

    private:
      PExpr*size_;
      PExpr*init_;
};

class PENewClass : public PExpr {

    public:
	// New without (or with default) constructor
      explicit PENewClass ();
	// New with constructor arguments
      explicit PENewClass (const std::list<named_pexpr_t> &p,
			   data_type_t *class_type = nullptr);

      ~PENewClass() override;

      virtual void dump(std::ostream&) const override;
	// Class objects don't have a useful width, but the expression
	// is IVL_VT_CLASS.
      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;
	// Note that class (new) expressions only appear in context
	// that uses this form of the elaborate_expr method. In fact,
	// the type argument is going to be a netclass_t object.
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;

    private:
      NetExpr* elaborate_expr_constructor_(Design*des, NetScope*scope,
					   const netclass_t*ctype,
					   NetExpr*obj, unsigned flags) const;

    private:
      std::vector<named_pexpr_t> parms_;
      data_type_t *class_type_;
};

class PENewCopy : public PExpr {
    public:
      explicit PENewCopy(PExpr*src);
      ~PENewCopy() override;

      virtual void dump(std::ostream&) const override;
	// Class objects don't have a useful width, but the expression
	// is IVL_VT_CLASS.
      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;
	// Note that class (new) expressions only appear in context
	// that uses this form of the elaborate_expr method. In fact,
	// the type argument is going to be a netclass_t object.
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;

    private:
      PExpr*src_;
};

class PENull : public PExpr {
    public:
      explicit PENull();
      ~PENull() override;

      virtual void dump(std::ostream&) const override;
      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
				     unsigned expr_wid,
                                     unsigned flags) const override;
};

// The '$' in a queue dimension or in a queue index (the last element).
class PEQueueDimension : public PExpr {
    public:
      void dump(std::ostream&) const override;
      unsigned test_width(Design*des, NetScope*scope,
			  width_mode_t&mode) override;
      NetExpr*elaborate_expr(Design*des, NetScope*scope,
			     ivl_type_t type, unsigned flags) const override;
      NetExpr*elaborate_expr(Design*des, NetScope*scope,
			     unsigned expr_wid, unsigned flags) const override;
};

// The index type of an associative array dimension: [data_type] or the
// wildcard [*] (a nil key type).
class PEAssocDimension : public PExpr {
    public:
      explicit PEAssocDimension(PExpr*key_type);
      ~PEAssocDimension() override;

      const PExpr*key_type() const { return key_type_; }

      void dump(std::ostream&) const override;
      unsigned test_width(Design*des, NetScope*scope,
			  width_mode_t&mode) override;
      NetExpr*elaborate_expr(Design*des, NetScope*scope,
			     ivl_type_t type, unsigned flags) const override;
      NetExpr*elaborate_expr(Design*des, NetScope*scope,
			     unsigned expr_wid, unsigned flags) const override;

    private:
      PExpr*key_type_;
};

class PENumber : public PExpr {

    public:
      explicit PENumber(verinum*vp);
      ~PENumber() override;

      const verinum& value() const;

      virtual void dump(std::ostream&) const override;
      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      virtual NetExpr  *elaborate_expr(Design*des, NetScope*scope,
				       ivl_type_t type, unsigned flags) const override;
      virtual NetEConst*elaborate_expr(Design*des, NetScope*,
				       unsigned expr_wid, unsigned) const override;
      virtual NetAssign_* elaborate_lval(Design*des,
					 NetScope*scope,
					 bool is_cassign,
					 bool is_force,
					 bool is_init = false) const override;

    private:
      verinum*const value_;
};

/*
 * This represents a string constant in an expression.
 *
 * The s parameter to the PEString constructor is a C string that this
 * class instance will take for its own. The caller should not delete
 * the string, the destructor will do it.
 */
class PEString : public PExpr {

    public:
      explicit PEString(char*s);
      ~PEString() override;

      std::string value() const;
      virtual void dump(std::ostream&) const override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				       ivl_type_t type, unsigned flags) const override;

      virtual NetEConst*elaborate_expr(Design*des, NetScope*,
				       unsigned expr_wid, unsigned) const override;

      NetExpr *elaborate_expr_uarray_(Design *des, NetScope *scope,
				      const netuarray_t *uarray_type,
				      const std::vector<netrange_t> &dims,
				      unsigned int cur_dim) const;
    private:
      char*text_;
};

class PETypename : public PExpr {
    public:
      explicit PETypename(data_type_t*data_type);
      ~PETypename() override;

      const data_type_t *get_type() const { return data_type_; }

      virtual void dump(std::ostream&) const override;
      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;
      bool test_type(Design *des, NetScope *scope) override;
      ivl_type_t elaborate_type(
		Design *des, NetScope *scope,
		type_elaboration_context_t context =
		      type_elaboration_context_t::DEFAULT) const override;

    private:
      data_type_t*data_type_;
};

class PEUnary : public PExpr {

    public:
      explicit PEUnary(char op, PExpr*ex);
      ~PEUnary() override;

      virtual void dump(std::ostream&out) const override;

      virtual void declare_implicit_nets(LexicalScope*scope, NetNet::Type type) override;

      virtual bool has_aa_term(Design*des, NetScope*scope) const override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
				     unsigned expr_wid,
                                     unsigned flags) const override;

    public:
      inline char get_op() const { return op_; }
      inline PExpr*get_expr() const { return expr_; }

    private:
      NetExpr* elaborate_expr_bits_(NetExpr*operand, unsigned expr_wid) const;

    private:
      char op_;
      PExpr*expr_;
};

class PEBinary : public PExpr {

    public:
      explicit PEBinary(char op, PExpr*l, PExpr*r);
      ~PEBinary() override;

      char peek_opcode() const { return op_; }
      const PExpr* peek_left() const { return left_; }
      const PExpr* peek_right() const { return right_; }

      virtual void dump(std::ostream&out) const override;

      virtual void declare_implicit_nets(LexicalScope*scope, NetNet::Type type) override;

      virtual bool has_aa_term(Design*des, NetScope*scope) const override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
				     unsigned expr_wid,
                                     unsigned flags) const override;

    protected:
      char op_;
      PExpr*left_;
      PExpr*right_;

      NetExpr*elaborate_expr_base_(Design*, NetExpr*lp, NetExpr*rp,
				   unsigned expr_wid) const;
      NetExpr*elaborate_eval_expr_base_(Design*, NetExpr*lp, NetExpr*rp,
					unsigned expr_wid) const;

      NetExpr*elaborate_expr_base_bits_(Design*, NetExpr*lp, NetExpr*rp,
                                        unsigned expr_wid) const;
      NetExpr*elaborate_expr_base_div_(Design*, NetExpr*lp, NetExpr*rp,
				       unsigned expr_wid) const;
      NetExpr*elaborate_expr_base_mult_(Design*, NetExpr*lp, NetExpr*rp,
					unsigned expr_wid) const;
      NetExpr*elaborate_expr_base_add_(Design*, NetExpr*lp, NetExpr*rp,
				       unsigned expr_wid) const;

};

/*
 * Here are a few specialized classes for handling specific binary
 * operators.
 */
class PEBComp  : public PEBinary {

    public:
      explicit PEBComp(char op, PExpr*l, PExpr*r);
      ~PEBComp() override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      NetExpr* elaborate_expr(Design*des, NetScope*scope,
			      unsigned expr_wid, unsigned flags) const override;

    private:
      unsigned l_width_;
      unsigned r_width_;
};

class PEInsideRange : public PExpr {
    public:
      PEInsideRange(PExpr*low, PExpr*high);
      ~PEInsideRange() override;
      void dump(std::ostream&out) const override;
      void declare_implicit_nets(LexicalScope*scope, NetNet::Type type) override;
      bool has_aa_term(Design*des, NetScope*scope) const override;
      PExpr*low() const { return low_; }
      PExpr*high() const { return high_; }
    private:
      PExpr*low_;
      PExpr*high_;
};

class PEInside : public PExpr {
    public:
	// A borrowed PEInside does not own its operands. It is used to
	// test the items of a "case inside" statement.
      PEInside(PExpr*value, std::list<PExpr*>*items, bool borrowed =false);
      ~PEInside() override;
      void dump(std::ostream&out) const override;
      void declare_implicit_nets(LexicalScope*scope, NetNet::Type type) override;
      bool has_aa_term(Design*des, NetScope*scope) const override;
      unsigned test_width(Design*des, NetScope*scope,
                          width_mode_t&mode) override;
      NetExpr*elaborate_expr(Design*des, NetScope*scope,
                             unsigned expr_wid, unsigned flags) const override;
    private:
      PExpr*value_;
      std::list<PExpr*>items_;
      bool borrowed_;
      unsigned operand_width_;
      bool signed_operands_;
      ivl_variable_type_t operand_type_;
};

/*
 * This derived class is for handling logical expressions: && and ||.
*/
class PEBLogic  : public PEBinary {

    public:
      explicit PEBLogic(char op, PExpr*l, PExpr*r);
      ~PEBLogic() override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      NetExpr* elaborate_expr(Design*des, NetScope*scope,
			      unsigned expr_wid, unsigned flags) const override;
};

/*
 * A couple of the binary operands have a special sub-expression rule
 * where the expression width is carried entirely by the left
 * expression, and the right operand is self-determined.
 */
class PEBLeftWidth  : public PEBinary {

    public:
      explicit PEBLeftWidth(char op, PExpr*l, PExpr*r);
      ~PEBLeftWidth() override =0;

      virtual NetExpr*elaborate_expr_leaf(Design*des, NetExpr*lp, NetExpr*rp,
					  unsigned expr_wid) const =0;

    protected:
      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     unsigned expr_wid,
                                     unsigned flags) const override;
};

class PEBPower  : public PEBLeftWidth {

    public:
      explicit PEBPower(char op, PExpr*l, PExpr*r);
      ~PEBPower() override;

      NetExpr*elaborate_expr_leaf(Design*des, NetExpr*lp, NetExpr*rp,
				  unsigned expr_wid) const override;
};

class PEBShift  : public PEBLeftWidth {

    public:
      explicit PEBShift(char op, PExpr*l, PExpr*r);
      ~PEBShift() override;

      NetExpr*elaborate_expr_leaf(Design*des, NetExpr*lp, NetExpr*rp,
				  unsigned expr_wid) const override;
};

/*
 * This class supports the ternary (?:) operator. The operator takes
 * three expressions, the test, the true result and the false result.
 */
class PETernary : public PExpr {

    public:
      explicit PETernary(PExpr*e, PExpr*t, PExpr*f);
      ~PETernary() override;

      virtual void dump(std::ostream&out) const override;

      virtual void declare_implicit_nets(LexicalScope*scope, NetNet::Type type) override;

      virtual bool has_aa_term(Design*des, NetScope*scope) const override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*,
		                     unsigned expr_wid,
                                     unsigned flags) const override;
      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type,
				     unsigned flags) const override;

    private:
      NetExpr* elaborate_condition_(Design*des, NetScope*scope,
				    unsigned flags) const;
      NetExpr* elab_and_eval_alternative_(Design*des, NetScope*scope,
					  PExpr*expr, unsigned expr_wid,
                                          unsigned flags, bool short_cct) const;

    private:
      PExpr*expr_;
      PExpr*tru_;
      PExpr*fal_;
};

/*
 * This class represents a parsed call to a function, including calls
 * to system functions. The parameters in the parms list are the
 * expressions that are passed as input to the ports of the function.
 */
class PECallFunction : public PExpr {
    public:
      explicit PECallFunction(const pform_name_t &n, const std::vector<named_pexpr_t> &parms);
	// Call a function with a scoped name.
      explicit PECallFunction(const pform_scoped_name_t &n,
			      const std::list<named_pexpr_t> &parms);

	// Used to convert a user function called as a task.
      explicit PECallFunction(const pform_scoped_name_t &n,
			      const std::vector<named_pexpr_t> &parms);

	// Call of system function (name is not hierarchical)
      explicit PECallFunction(perm_string n, const std::vector<named_pexpr_t> &parms);
      explicit PECallFunction(perm_string n);

	// std::list versions. Should be removed!
      explicit PECallFunction(const pform_name_t &n, const std::list<named_pexpr_t> &parms);
      explicit PECallFunction(perm_string n, const std::list<named_pexpr_t> &parms);

	// SystemVerilog: prefix().method(args) — prefix elaborates to a class handle.
      explicit PECallFunction(PExpr* chain_prefix, const pform_name_t &method,
			      const std::vector<named_pexpr_t> &parms);
      explicit PECallFunction(PExpr* chain_prefix, const pform_name_t &method,
			      const std::list<named_pexpr_t> &parms);

	// SystemVerilog: q.find with (expr) — iterator "item"/"index" in expr.
      void set_with_clause(PExpr* with_expr);
      const PExpr* peek_with_clause(void) const { return with_expr_; }

      ~PECallFunction() override;

	// For chained-call resolution (path is only the final method name).
      const pform_scoped_name_t& peek_path(void) const { return path_; }
      const PExpr* peek_chain_prefix(void) const { return chain_prefix_; }

      virtual void dump(std::ostream &) const override;

      virtual void declare_implicit_nets(LexicalScope*scope, NetNet::Type type) override;

      virtual bool has_aa_term(Design*des, NetScope*scope) const override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     ivl_type_t type, unsigned flags) const override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     unsigned expr_wid, unsigned flags) const override;

      virtual unsigned test_width(Design*des, NetScope*scope,
				  width_mode_t&mode) override;

    private:
      pform_scoped_name_t path_;
      std::vector<named_pexpr_t> parms_;
	// If non-null, this call is prefix().tail_name(...) (SV method chain).
      PExpr* chain_prefix_ = nullptr;
      PExpr* with_expr_ = nullptr;

	// Reuse the iterator scope during sizing and elaboration of this call.
      mutable NetNet* fixed_item_ = nullptr;
      mutable NetNet* fixed_index_ = nullptr;
      void prepare_fixed_iterator_(NetScope*scope, ivl_type_t element) const;

      NetNet* queue_item_ = nullptr;
      NetNet* queue_index_ = nullptr;
      unsigned test_width_reduction_(Design*des, NetScope*scope, ivl_type_t element);

        // For system functions.
      bool is_overridden_;

      bool check_call_matches_definition_(Design*des, NetScope*dscope) const;


      NetExpr* cast_to_width_(NetExpr*expr, unsigned wid) const;

      NetExpr* elaborate_expr_(Design *des, NetScope *scope,
			       unsigned flags) const;

      NetExpr* elaborate_expr_method_(Design*des, NetScope*scope,
				      symbol_search_results&search_results)
				      const;
      NetExpr* elaborate_assoc_method_(Design*des, NetScope*scope,
				       const netassoc_t*assoc,
				       NetExpr*sub_expr,
				       perm_string method_name) const;
      NetExpr* elaborate_expr_method_par_(Design*des, NetScope*scope,
					  const symbol_search_results&search_results)
					  const;


      NetExpr* elaborate_sfunc_(Design*des, NetScope*scope,
                                unsigned expr_wid,
                                unsigned flags) const;
      NetExpr* elaborate_access_func_(Design*des, NetScope*scope, ivl_nature_t)
                                      const;
      unsigned test_width_sfunc_(Design*des, NetScope*scope,
			         width_mode_t&mode);
      unsigned test_width_method_(Design*des, NetScope*scope,
				  const symbol_search_results&search_results,
				  width_mode_t&mode);
      unsigned test_width_string_method_(perm_string method_name);
      unsigned test_width_enum_method_(const netenum_t*enum_type,
				       perm_string method_name);
      NetExpr* elaborate_string_method_(Design*des, NetScope*scope,
					NetExpr*sub_expr,
					perm_string method_name) const;

      NetExpr*elaborate_base_(Design*des, NetScope*scope, NetScope*dscope,
			      unsigned flags) const;

      unsigned elaborate_arguments_(Design*des, NetScope*scope,
                                    const NetFuncDef*def, bool need_const,
                                    std::vector<NetExpr*>&parms,
                                    unsigned parm_off,
                                    const std::vector<named_pexpr_t>*src_parms = nullptr) const;

      NetExpr* elaborate_class_method_net_(Design*des, NetScope*scope,
					   NetNet*net, const netclass_t*class_type,
					   perm_string method_name,
					   const std::vector<named_pexpr_t>*src_parms,
					   bool nonvirtual = false) const;

      NetExpr* elaborate_class_method_net_this_(Design*des, NetScope*scope,
						NetExpr* this_expr,
						const netclass_t*class_type,
						perm_string method_name,
						const std::vector<named_pexpr_t>*src_parms,
						bool nonvirtual = false) const;

      NetExpr* elaborate_expr_method_chained_(Design*des, NetScope*scope,
					     symbol_search_results&search_results) const;

      NetExpr* elaborate_expr_chain_(Design*des, NetScope*scope, unsigned flags) const;

      unsigned test_width_chain_(Design*des, NetScope*scope, width_mode_t&mode);
};

/* Support SystemVerilog size and type casts. */
class PECast : public PExpr {

    public:
      explicit PECast(PExpr *target, PExpr *base);
      ~PECast() override = default;

      void dump(std::ostream &out) const override;

      NetExpr *elaborate_expr(Design *des, NetScope *scope,
			      ivl_type_t type, unsigned int flags) const override;

      NetExpr *elaborate_expr(Design *des, NetScope *scope,
			      unsigned int expr_wid,
			      unsigned int flags) const override;

      bool has_aa_term(Design *des, NetScope *scope) const override;

      unsigned int test_width(Design *des, NetScope *scope,
			      width_mode_t &mode) override;

    private:
      NetExpr *elaborate_size_cast_(Design *des, NetScope *scope,
				    unsigned int expr_wid,
				    unsigned int target_width,
				    bool signed_flag,
				    unsigned int flags) const;
      NetExpr *elaborate_type_cast_(Design *des, NetScope *scope,
				    unsigned int expr_wid,
				    ivl_type_t target_type,
				    unsigned int target_width,
				    bool signed_flag,
				    unsigned int flags) const;

      enum class target_kind_t {
	    ERROR,
	    SIZE,
	    TYPE
      };

      struct target_info_t {
	    target_kind_t kind = target_kind_t::ERROR;
	    ivl_type_t type = nullptr;
	    unsigned int width = 0;
      };

      target_info_t resolve_target_(Design *des, NetScope *scope) const;
      target_info_t target_for_scope_(Design *des, NetScope *scope) const;

      std::unique_ptr<PExpr> target_;
      std::unique_ptr<PExpr> base_;

	// Cast targets can depend on parameters in the instance scope. Width
	// testing and expression elaboration run sequentially for one scope, so
	// retain only the most recent result.
      const NetScope *target_scope_ = nullptr;
      target_info_t target_info_;
      bool target_resolved_ = false;
};

/*
 * Support the SystemVerilog sign cast.
 */
class PECastSign : public PExpr {

    public:
      explicit PECastSign(bool signed_flag, PExpr *base);
      ~PECastSign() override = default;

      void dump(std::ostream &out) const override;

      NetExpr* elaborate_expr(Design *des, NetScope *scope,
			      unsigned expr_wid, unsigned flags) const override;

      virtual bool has_aa_term(Design *des, NetScope *scope) const override;

      unsigned test_width(Design *des, NetScope *scope, width_mode_t &mode) override;

    private:
      std::unique_ptr<PExpr> base_;
};

/*
 * This class is used for error recovery. All methods do nothing and return
 * null or default values.
 */
class PEVoid : public PExpr {

    public:
      explicit PEVoid();
      ~PEVoid() override;

      virtual NetExpr*elaborate_expr(Design*des, NetScope*scope,
				     unsigned expr_wid,
                                     unsigned flags) const override;
};

#endif /* IVL_PExpr_H */
