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

# include "config.h"

# include  <algorithm>
# include  <iostream>

# include  "compiler.h"
# include  "PExpr.h"
# include  "PGate.h"
# include  "PGenerate.h"
# include  "PPackage.h"
# include  "PWire.h"
# include  "Module.h"
# include  "ivl_assert.h"
# include  "netmisc.h"
# include  "util.h"
# include  <typeinfo>

using namespace std;

PExpr::PExpr()
: expr_type_(IVL_VT_NO_TYPE)
{
      expr_width_  = 0;
      min_width_   = 0;
      signed_flag_ = false;
}

PExpr::~PExpr()
{
}

void PExpr::declare_implicit_nets(LexicalScope*, NetNet::Type)
{
}

bool PExpr::has_aa_term(Design*, NetScope*) const
{
      return false;
}

NetNet* PExpr::elaborate_lnet(Design*, NetScope*, bool) const
{
      cerr << get_fileline() << ": error: "
           << "expression not valid in assign l-value: "
           << *this << endl;
      return 0;
}

NetNet* PExpr::elaborate_bi_net(Design*, NetScope*, bool) const
{
      cerr << get_fileline() << ": error: "
           << "expression not valid as argument to inout port: "
           << *this << endl;
      return 0;
}

bool PExpr::is_collapsible_net(Design*, NetScope*, NetNet::PortType) const
{
      return false;
}


const char* PExpr::width_mode_name(width_mode_t mode)
{
      switch (mode) {
          case PExpr::SIZED:
            return "sized";
          case PExpr::UNSIZED:
            return "unsized";
          case PExpr::EXPAND:
            return "expand";
          case PExpr::LOSSLESS:
            return "lossless";
          case PExpr::UPSIZE:
            return "upsize";
          default:
            return "??";
      }
}

PEAssignPattern::PEAssignPattern()
{
}

PEAssignPattern::PEAssignPattern(const list<PExpr*>&p)
: parms_(p.begin(), p.end())
{
}

PEAssignPattern::PEAssignPattern(const list<pattern_item_t>&p)
{
      for (const auto &item : p) {
	    if (item.key)
		  keyed_.push_back(item);
	    else
		  default_ = item.value;
      }
}

PEAssignPattern::PEAssignPattern(PExpr*r, const list<PExpr*>&p)
: parms_(p.begin(), p.end()), repeat_(r)
{
}

PEAssignPattern::~PEAssignPattern()
{
}

bool PEAssignPattern::has_aa_term(Design*des, NetScope*scope) const
{
      bool flag = false;
      for (const auto *parm : parms_) {
	    if (parm)
		  flag = parm->has_aa_term(des, scope) || flag;
      }
      for (const auto &item : keyed_) {
	    if (item.value)
		  flag = item.value->has_aa_term(des, scope) || flag;
      }
      if (default_)
	    flag = default_->has_aa_term(des, scope) || flag;
      if (repeat_)
	    flag = repeat_->has_aa_term(des, scope) || flag;
      return flag;
}

PEBinary::PEBinary(char op, PExpr*l, PExpr*r)
: op_(op), left_(l), right_(r)
{
}

PEBinary::~PEBinary()
{
}

void PEBinary::declare_implicit_nets(LexicalScope*scope, NetNet::Type type)
{
      if (left_) left_->declare_implicit_nets(scope, type);
      if (right_) right_->declare_implicit_nets(scope, type);
}

bool PEBinary::has_aa_term(Design*des, NetScope*scope) const
{
      ivl_assert(*this, left_ && right_);
      return left_->has_aa_term(des, scope) || right_->has_aa_term(des, scope);
}

PECast::PECast(PExpr *target, PExpr *base)
: target_(target), base_(base)
{
}

bool PECast::has_aa_term(Design *des, NetScope *scope) const
{
	return base_->has_aa_term(des, scope);
}

PECastSign::PECastSign(bool signed_flag, PExpr *base)
: base_(base)
{
    signed_flag_ = signed_flag;
}

bool PECastSign::has_aa_term(Design *des, NetScope *scope) const
{
	return base_->has_aa_term(des, scope);
}

PEBComp::PEBComp(char op, PExpr*l, PExpr*r)
: PEBinary(op, l, r)
{
      l_width_ = 0;
      r_width_ = 0;
}

PEBComp::~PEBComp()
{
}

PEInsideRange::PEInsideRange(PExpr*low, PExpr*high)
: low_(low), high_(high)
{
}

PEInsideRange::~PEInsideRange()
{
      delete low_;
      delete high_;
}

void PEInsideRange::dump(ostream&out) const
{
      out << '[' << *low_ << ':' << *high_ << ']';
}

void PEInsideRange::declare_implicit_nets(LexicalScope*scope,
					  NetNet::Type type)
{
      low_->declare_implicit_nets(scope, type);
      high_->declare_implicit_nets(scope, type);
}

bool PEInsideRange::has_aa_term(Design*des, NetScope*scope) const
{
      return low_->has_aa_term(des, scope) ||
             high_->has_aa_term(des, scope);
}

PEInside::PEInside(PExpr*value, std::list<PExpr*>*items, bool borrowed)
: value_(value), items_(), borrowed_(borrowed), operand_width_(0),
  signed_operands_(false), operand_type_(IVL_VT_NO_TYPE)
{
      if (items) {
	    items_.splice(items_.end(), *items);
	    delete items;
      }
}

PEInside::~PEInside()
{
      if (borrowed_)
	    return;
      delete value_;
      for (PExpr*item : items_)
	    delete item;
}

void PEInside::dump(ostream&out) const
{
      out << *value_ << " inside {";
      bool first = true;
      for (PExpr*item : items_) {
	    if (!first) out << ", ";
	    out << *item;
	    first = false;
      }
      out << '}';
}

void PEInside::declare_implicit_nets(LexicalScope*scope, NetNet::Type type)
{
      value_->declare_implicit_nets(scope, type);
      for (PExpr*item : items_)
	    item->declare_implicit_nets(scope, type);
}

bool PEInside::has_aa_term(Design*des, NetScope*scope) const
{
      if (value_->has_aa_term(des, scope))
	    return true;
      for (PExpr*item : items_)
	    if (item->has_aa_term(des, scope))
		  return true;
      return false;
}

PEBLogic::PEBLogic(char op, PExpr*l, PExpr*r)
: PEBinary(op, l, r)
{
      ivl_assert(*this, op == 'a' || op == 'o' || op == 'q' || op == 'Q');
}

PEBLogic::~PEBLogic()
{
}

PEBLeftWidth::PEBLeftWidth(char op, PExpr*l, PExpr*r)
: PEBinary(op, l, r)
{
}

PEBLeftWidth::~PEBLeftWidth()
{
}

PEBPower::PEBPower(char op, PExpr*l, PExpr*r)
: PEBLeftWidth(op, l, r)
{
}

PEBPower::~PEBPower()
{
}

PEBShift::PEBShift(char op, PExpr*l, PExpr*r)
: PEBLeftWidth(op, l, r)
{
}

PEBShift::~PEBShift()
{
}

PECallFunction::PECallFunction(const pform_name_t &n, const vector<named_pexpr_t> &parms)
: path_(n), parms_(parms), is_overridden_(false)
{
}

PECallFunction::PECallFunction(const pform_scoped_name_t &n,
			       const vector<named_pexpr_t> &parms)
: path_(n), parms_(parms), is_overridden_(false)
{
}

static pform_name_t pn_from_ps(perm_string n)
{
      name_component_t tmp_name (n);
      pform_name_t tmp;
      tmp.push_back(tmp_name);
      return tmp;
}

PECallFunction::PECallFunction(const pform_scoped_name_t &n,
			       const list<named_pexpr_t> &parms)
: path_(n), parms_(parms.begin(), parms.end()), is_overridden_(false)
{
}

PECallFunction::PECallFunction(perm_string n, const vector<named_pexpr_t> &parms)
: path_(pn_from_ps(n)), parms_(parms), is_overridden_(false)
{
}

PECallFunction::PECallFunction(perm_string n)
: path_(pn_from_ps(n)), is_overridden_(false)
{
}

// NOTE: Anachronism. Try to work all use of svector out.
PECallFunction::PECallFunction(const pform_name_t &n, const list<named_pexpr_t> &parms)
: path_(n), parms_(parms.begin(), parms.end()), is_overridden_(false)
{
}

PECallFunction::PECallFunction(perm_string n, const list<named_pexpr_t> &parms)
: path_(pn_from_ps(n)), parms_(parms.begin(), parms.end()), is_overridden_(false)
{
}

PECallFunction::PECallFunction(PExpr* chain_prefix, const pform_name_t &method,
			       const vector<named_pexpr_t> &parms)
: path_(method), parms_(parms), chain_prefix_(chain_prefix), is_overridden_(false)
{
}

PECallFunction::PECallFunction(PExpr* chain_prefix, const pform_name_t &method,
			       const list<named_pexpr_t> &parms)
: path_(method), parms_(parms.begin(), parms.end()),
  chain_prefix_(chain_prefix), is_overridden_(false)
{
}

void PECallFunction::set_with_clause(PExpr* with_expr)
{
      delete with_expr_;
      with_expr_ = with_expr;
}

PECallFunction::~PECallFunction()
{
      delete chain_prefix_;
      delete with_expr_;
}

void PECallFunction::declare_implicit_nets(LexicalScope*scope, NetNet::Type type)
{
      if (chain_prefix_) {
	    chain_prefix_->declare_implicit_nets(scope, type);
      }
      if (with_expr_) {
	    with_expr_->declare_implicit_nets(scope, type);
      }
      for (const auto &parm : parms_) {
	    if (parm.parm) {
		  parm.parm->declare_implicit_nets(scope, type);
		}
      }
}

bool PECallFunction::has_aa_term(Design*des, NetScope*scope) const
{
      if (chain_prefix_ && chain_prefix_->has_aa_term(des, scope)) {
	    return true;
      }
      if (with_expr_ && with_expr_->has_aa_term(des, scope)) {
	    return true;
      }
      for (const auto &parm : parms_) {
	    if (parm.parm && parm.parm->has_aa_term(des, scope)) {
		  return true;
		}
      }
      return false;
}

PEConcat::PEConcat(const list<PExpr*>&p, PExpr*r)
: parms_(p.begin(), p.end()), width_modes_(SIZED, p.size()), repeat_(r)
{
      tested_scope_ = 0;
      repeat_count_ = 1;
}

PEConcat::~PEConcat()
{
      delete repeat_;
}

void PEConcat::declare_implicit_nets(LexicalScope*scope, NetNet::Type type)
{
      for (unsigned idx = 0 ; idx < parms_.size() ; idx += 1) {
	    parms_[idx]->declare_implicit_nets(scope, type);
      }
}

bool PEConcat::has_aa_term(Design*des, NetScope*scope) const
{
      bool flag = false;
      for (unsigned idx = 0 ; idx < parms_.size() ; idx += 1) {
	    flag = parms_[idx]->has_aa_term(des, scope) || flag;
      }
      if (repeat_)
            flag = repeat_->has_aa_term(des, scope) || flag;

      return flag;
}

PEStreamingConcat::PEStreamingConcat(bool reverse, PExpr*slice,
				     const list<PExpr*>&p)
: reverse_(reverse), slice_(slice), parms_(p.begin(), p.end())
{
}

bool PEStreamingConcat::has_aa_term(Design*des, NetScope*scope) const
{
      bool flag = false;
      for (const PExpr*parm : parms_)
	    flag = parm->has_aa_term(des, scope) || flag;

      return flag;
}

PEEvent::PEEvent(PEEvent::edge_t t, PExpr*e)
: type_(t), expr_(e), iff_(nullptr)
{
}

PEEvent::~PEEvent()
{
}

PEEvent::edge_t PEEvent::type() const
{
      return type_;
}

bool PEEvent::has_aa_term(Design*des, NetScope*scope) const
{
      ivl_assert(*this, expr_);
      bool flag = expr_->has_aa_term(des, scope);
      if (iff_)
	    flag = iff_->has_aa_term(des, scope) || flag;
      return flag;
}

PExpr* PEEvent::expr() const
{
      return expr_;
}

void PEEvent::set_iff(PExpr*cond)
{
      iff_ = cond;
}

PExpr* PEEvent::iff() const
{
      return iff_;
}

PENull::PENull(void)
{
}

PENull::~PENull()
{
}

PEFNumber::PEFNumber(verireal*v)
: value_(v)
{
}

PEFNumber::~PEFNumber()
{
      delete value_;
}

const verireal& PEFNumber::value() const
{
      return *value_;
}

PEIdent::PEIdent(const pform_name_t&that, unsigned lexical_pos,
		 bool no_implicit_sig)
: path_(that), no_implicit_sig_(no_implicit_sig)
{
      LineInfo::lexical_pos(lexical_pos);
}

PEIdent::PEIdent(perm_string s, unsigned lexical_pos, bool no_implicit_sig)
: no_implicit_sig_(no_implicit_sig)
{
      LineInfo::lexical_pos(lexical_pos);
      path_.name.push_back(name_component_t(s));
}

PEIdent::PEIdent(const pform_scoped_name_t&that)
: path_(that), no_implicit_sig_(true)
{
}

PEIdent::~PEIdent()
{
}

static bool find_enum_constant(LexicalScope*scope, perm_string name)
{
      return std::any_of(scope->enum_sets.cbegin(), scope->enum_sets.cend(),
                         [name](const enum_type_t *cur) {
	    return std::any_of(cur->names->cbegin(), cur->names->cend(),
	                       [name](const enum_name_t&idx){return idx.name == name;});
      });
}

static bool is_typedef_identifier(LexicalScope *scope, perm_string name)
{
      while (scope) {
            auto import = scope->explicit_imports.find(name);
            if (import != scope->explicit_imports.end()) {
                  // An explicit import shadows declarations in outer scopes.
                  const auto &typedefs = import->second.package->typedefs;
                  return typedefs.find(name) != typedefs.end();
            }

            if (scope->typedefs.find(name) != scope->typedefs.end())
                  return true;

            // A local non-type declaration also hides outer typedefs.
            if (scope->local_symbols.find(name) != scope->local_symbols.end())
                  return false;

            scope = scope->parent_scope();
      }

      return false;
}

static bool is_interface_port_name(const LexicalScope*scope, perm_string name)
{
      const Module*mod = dynamic_cast<const Module*>(scope);
      if (!mod)
            return false;

      return std::any_of(mod->ports.cbegin(), mod->ports.cend(),
                         [name](const Module::port_t*port) {
	    return port && port->is_interface_port() && port->name == name;
      });
}

void PEIdent::declare_implicit_nets(LexicalScope*scope, NetNet::Type type)
{
        /* We create an implicit wire if:
	   - this is a simple identifier
           - an identifier of that name has not already been declared in
             any enclosing scope.
	   - this is not an implicit named port connection */
     if (no_implicit_sig_)
	    return;
     if (path_.is_scoped())
	    return;
     if (path_.name.size() == 1 && path_.name.front().index.empty()) {
            perm_string name = path_.name.front().name;
            if (is_typedef_identifier(scope, name))
                  return;

            LexicalScope*ss = scope;
            while (ss) {
                  if (ss->explicit_imports.count(name)) return;
                  if (ss->wires.find(name) != ss->wires.end())
                        return;
                  if (ss->parameters.find(name) != ss->parameters.end())
                        return;
                  if (ss->genvars.find(name) != ss->genvars.end())
                        return;
                  if (ss->events.find(name) != ss->events.end())
                        return;
                  if (find_enum_constant(ss, name))
                        return;
                  /* The index of a generate loop is an implicit
                     localparam inside the loop body. When it was
                     declared in the loop header (for (genvar i = ...)),
                     it is not in the genvars of any enclosing scope. */
                  if (const PGenerate*gen = dynamic_cast<const PGenerate*>(ss)) {
                        if (gen->scheme_type == PGenerate::GS_LOOP
                            && gen->loop_index == name)
                              return;
                  }
                  /* Instance names and interface port names are declared
                     too. An implicit net would hide an interface instance
                     or interface port that is connected to an interface
                     port. */
                  auto sym = ss->local_symbols.find(name);
                  if (sym != ss->local_symbols.end()
                      && dynamic_cast<const PGModule*>(sym->second))
                        return;
                  if (is_interface_port_name(ss, name))
                        return;
                  /* Strictly speaking, we should also check for name clashes
                     with tasks, functions, named blocks, and generate
                     blocks. However, this information is not readily
                     available. As these names would not be legal in this
                     context, we can declare implicit nets here and rely on
                     later checks for name clashes to report the error. */

                  ss = ss->parent_scope();
            }
            PWire*net = new PWire(name, lexical_pos(), type, NetNet::NOT_A_PORT);
            net->set_line(*this);
            scope->wires[name] = net;
            if (warn_implicit) {
                  cerr << get_fileline() << ": warning: implicit "
                       "definition of wire '" << name << "'." << endl;
            }
      }
}

bool PEIdent::has_aa_term(Design*des, NetScope*scope) const
{
      symbol_search_results sr;
      if (!symbol_search(this, des, scope, path_, lexical_pos(), &sr))
	    return false;

      if (sr.type_def)
	    return false;

      // Class properties are not considered automatic since a non-blocking
      // assignment to an object stored in an automatic variable is supposed to
      // capture a reference to the object, not the variable.
      if (!sr.path_tail.empty() && sr.net && sr.net->class_type())
	    return false;

      return sr.scope->is_auto();
}

PENewArray::PENewArray(PExpr*size_expr, PExpr*init_expr)
: size_(size_expr), init_(init_expr)
{
}

PENewArray::~PENewArray()
{
      delete size_;
}

PENewClass::PENewClass(void)
{
}

PENewClass::PENewClass(const list<named_pexpr_t> &p, data_type_t *class_type)
: parms_(p.begin(), p.end()), class_type_(class_type)
{
}

PENewClass::~PENewClass()
{
}

PENewCopy::PENewCopy(PExpr*src)
: src_(src)
{
}

PENewCopy::~PENewCopy()
{
}

PENumber::PENumber(verinum*vp)
: value_(vp)
{
      ivl_assert(*this, vp);
}

PENumber::~PENumber()
{
      delete value_;
}

const verinum& PENumber::value() const
{
      return *value_;
}

PEString::PEString(char*s)
: text_(s)
{
}

PEString::~PEString()
{
      delete[]text_;
}

string PEString::value() const
{
      return text_;
}

PETernary::PETernary(PExpr*e, PExpr*t, PExpr*f)
: expr_(e), tru_(t), fal_(f)
{
}

PETernary::~PETernary()
{
}

void PETernary::declare_implicit_nets(LexicalScope*scope, NetNet::Type type)
{
      ivl_assert(*this, expr_ && tru_ && fal_);
      expr_->declare_implicit_nets(scope, type);
      tru_->declare_implicit_nets(scope, type);
      fal_->declare_implicit_nets(scope, type);
}

bool PETernary::has_aa_term(Design*des, NetScope*scope) const
{
      ivl_assert(*this, expr_ && tru_ && fal_);
      return expr_->has_aa_term(des, scope)
           || tru_->has_aa_term(des, scope)
           || fal_->has_aa_term(des, scope);
}

PETypename::PETypename(data_type_t*dt)
: data_type_(dt)
{
}

PETypename::~PETypename()
{
}

PEUnary::PEUnary(char op, PExpr*ex)
: op_(op), expr_(ex)
{
}

PEUnary::~PEUnary()
{
}

void PEUnary::declare_implicit_nets(LexicalScope*scope, NetNet::Type type)
{
      ivl_assert(*this, expr_);
      expr_->declare_implicit_nets(scope, type);
}

bool PEUnary::has_aa_term(Design*des, NetScope*scope) const
{
      ivl_assert(*this, expr_);
      return expr_->has_aa_term(des, scope);
}

PEVoid::PEVoid()
{
}

PEVoid::~PEVoid()
{
}
