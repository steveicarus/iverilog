/*
 * Copyright (c) 1998-2026 Stephen Williams (steve@icarus.com)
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

/*
 * Elaboration takes as input a complete parse tree and the name of a
 * root module, and generates as output the elaborated design. This
 * elaborated design is presented as a Module, which does not
 * reference any other modules. It is entirely self contained.
 */

# include  <algorithm>
# include  <typeinfo>
# include  <climits>
# include  <cmath>
# include  <cstdlib>
# include  <cstring>
# include  <iostream>
# include  <sstream>
# include  <list>
# include  <memory>
# include  "pform.h"
# include  "PClass.h"
# include  "PEvent.h"
# include  "PGenerate.h"
# include  "PPackage.h"
# include  "PScope.h"
# include  "PSpec.h"
# include  "PTimingCheck.h"
# include  "netlist.h"
# include  "netenum.h"
# include  "netvector.h"
# include  "netdarray.h"
# include  "netqueue.h"
# include  "netparray.h"
# include  "netscalar.h"
# include  "netclass.h"
# include  "netmisc.h"
# include  "PModport.h"
# include  "util.h"
# include  "parse_api.h"
# include  "compiler.h"
# include  "ivl_assert.h"
# include "map_named_args.h"

using namespace std;

// Implemented in elab_scope.cc
extern void set_scope_timescale(Design*des, NetScope*scope, const PScope*pscope);

void PGate::elaborate(Design*, NetScope*) const
{
      cerr << "internal error: what kind of gate? " <<
	    typeid(*this).name() << endl;
}

unsigned PGate::calculate_array_size_(Design*des, NetScope*scope,
				      long&high, long&low) const
{
      if (ranges_ && ranges_->size() > 1) {
	    if (gn_system_verilog()) {
		  cerr << get_fileline() << ": sorry: Multi-dimensional"
		       << " arrays of instances are not yet supported." << endl;
	    } else {
		  cerr << get_fileline() << ": error: Multi-dimensional"
		       << " arrays of instances require SystemVerilog." << endl;
	    }
	    des->errors += 1;
	    return 0;
      }

      unsigned size = 1;
      high = 0;
      low = 0;

      if (ranges_) {
	    if (!evaluate_range(des, scope, this, ranges_->front(), high, low))
		return 0;

	    if (high > low)
		  size = high - low + 1;
	    else
		  size = low - high + 1;

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": debug: PGate: Make array "
		       << "[" << high << ":" << low << "]" << " of "
		       << size << " instances for " << get_name() << endl;
	    }
      }

      return size;
}

/*
 * Elaborate the continuous assign. (This is *not* the procedural
 * assign.) Elaborate the lvalue and rvalue, and do the assignment.
 */
void PGAssign::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      drive_strength_t drive = strength();
      delay_exprs_t delays;
      eval_delays(des, scope, delays, true);

      ivl_assert(*this, pin(0));
      ivl_assert(*this, pin(1));

	/* Elaborate the l-value. */
        // A continuous assignment can drive a variable if the default strength is used.
      bool var_allowed_in_sv = !drive.has_drive();
      NetNet*lval = pin(0)->elaborate_lnet(des, scope, var_allowed_in_sv);
      if (lval == 0) {
	    return;
      }

	// The net functors cannot carry string values, so a string
	// variable (or array of strings) cannot be driven here.
      if (lval->data_type() == IVL_VT_STRING) {
	    cerr << get_fileline() << ": sorry: Continuous assignment to"
	         << " string variable `" << lval->name() << "` is not"
	         << " supported." << endl;
	    des->errors += 1;
	    return;
      }

	// If this turns out to be an assignment to an unpacked array,
	// then handle that special case elsewhere.
      if (lval->unpacked_dimensions() > 0) {
	    elaborate_unpacked_array_(des, scope, lval, drive, delays);
	    return;
      }

      ivl_assert(*this, lval->pin_count() == 1);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PGAssign::elaborate: elaborated l-value"
		 << " width=" << lval->vector_width()
		 << ", pin_count=" << lval->pin_count() << endl;
      }

      NetExpr*rval_expr = elaborate_rval_expr(des, scope, lval->net_type(), pin(1));

      if (rval_expr == 0) {
	    cerr << get_fileline() << ": error: Unable to elaborate r-value: "
		 << *pin(1) << endl;
	    des->errors += 1;
	    return;
      }

      unsigned errors = des->errors;
      NetNet*rval = rval_expr->synthesize(des, scope, rval_expr);

      if (rval == 0) {
	      // The synthesis may have reported the error already.
	    if (des->errors == errors) {
		  cerr << get_fileline() << ": internal error: "
		       << "Failed to synthesize expression: " << *rval_expr << endl;
		  des->errors += 1;
	    }
	    delete rval_expr;
	    return;
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: PGAssign: elaborated r-value"
		 << " width="<< rval->vector_width()
		 << ", type="<< rval->data_type()
		 << ", expr=" << *rval_expr << endl;
      }

      ivl_assert(*this, lval && rval);
      ivl_assert(*this, rval->pin_count() == 1);

	// Detect the case that the rvalue-expression is a simple
	// expression. In this case, we will need to create a driver
	// (later) to carry strengths.
      bool need_driver_flag = false;
      if (dynamic_cast<NetESignal*>(rval_expr) ||!rval->is_linked())
	    need_driver_flag = true;

	// A cast or a concatenation with one nonempty operand
	// can return the input net or a signedness alias of it.
	// Keep other l-value drivers from driving that source.
      if (const auto*sel = dynamic_cast<NetESelect*>(rval_expr)) {
	    if (!sel->select() && sel->expr_width() == sel->sub_expr()->expr_width())
		  need_driver_flag = true;
      } else if (const auto*cat = dynamic_cast<NetEConcat*>(rval_expr)) {
	    if (cat->repeat() == 1) {
		  unsigned count = 0;
		  for (unsigned idx = 0; idx < cat->nparms() && count < 2; ++idx)
			if (cat->parm(idx)->expr_width()) count += 1;
		  if (count == 1) need_driver_flag = true;
	    }
      }

	// expression elaboration should have caused the rval width to
	// match the l-value by now.
      if (rval->vector_width() < lval->vector_width()) {
	    cerr << get_fileline() << ": internal error: "
		 << "lval-rval width mismatch: "
		 << "rval->vector_width()==" << rval->vector_width()
		 << ", lval->vector_width()==" << lval->vector_width() << endl;
      }
      ivl_assert(*this, rval->vector_width() >= lval->vector_width());

	/* If the r-value insists on being larger than the l-value,
	   use a part select to chop it down down to size. */
      if (lval->vector_width() < rval->vector_width()) {
	    NetPartSelect*tmp = new NetPartSelect(rval, 0,lval->vector_width(),
						  NetPartSelect::VP);
	    des->add_node(tmp);
	    tmp->set_line(*this);
	    const netvector_t*osig_vec = new netvector_t(rval->data_type(),
	                                                 lval->vector_width()-1,0);
	    NetNet*osig = new NetNet(scope, scope->local_symbol(),
				     NetNet::TRI, osig_vec);
	    osig->set_line(*this);
	    osig->local_flag(true);
	    connect(osig->pin(0), tmp->pin(0));
	    rval = osig;
	    need_driver_flag = false;
      }

	/* A select (including a signedness cast) or a concatenation can
	 * reuse an existing signal. Give the assignment its own driver
	 * to carry strengths or delays independently of other loads. */
      if ((drive.has_drive() || delays.has_delay()) &&
          ((dynamic_cast<NetESelect*>(rval_expr)) ||
	   (dynamic_cast<NetEConcat*>(rval_expr)))) {
	    need_driver_flag = true;
      }

      if (need_driver_flag) {
	    NetBUFZ*driver = new NetBUFZ(scope, scope->local_symbol(),
					 rval->vector_width(), false);
	    driver->set_line(*this);
	    des->add_node(driver);

	    connect(rval->pin(0), driver->pin(1));

	    const netvector_t*tmp_vec = new netvector_t(rval->data_type(),
	                                                rval->vector_width()-1,0);
	    NetNet*tmp = new NetNet(scope, scope->local_symbol(),
				    NetNet::WIRE, tmp_vec);
	    tmp->set_line(*this);
	    tmp->local_flag(true);

	    connect(driver->pin(0), tmp->pin(0));

	    rval = tmp;
      }

	/* Set the drive and delays for the r-val. */

      if (drive.has_drive())
	    rval->pin(0).drivers_drive(drive);

      if (delays.has_delay())
	    rval->pin(0).drivers_delays(delays);

      connect(lval->pin(0), rval->pin(0));

      if (lval->local_flag())
	    delete lval;

}

NetNet *elaborate_unpacked_array(Design *des, NetScope *scope, const LineInfo &loc,
			         const NetNet *lval, PExpr *expr)
{
      NetNet *expr_net;
      const PEIdent* ident = dynamic_cast<PEIdent*> (expr);
      if (!ident) {
	    if (dynamic_cast<PEConcat*> (expr)) {
		  cout << loc.get_fileline() << ": sorry: Continuous assignment"
		       << " of array concatenation is not yet supported."
		       << endl;
		  des->errors++;
		  return nullptr;
	    } else if (dynamic_cast<PEAssignPattern*> (expr) ||
	               dynamic_cast<PEString*> (expr)) {
		  auto net_expr = elaborate_rval_expr(des, scope, lval->array_type(), expr);
		  if (! net_expr) return nullptr;
		  expr_net = net_expr->synthesize(des, scope, net_expr);
	    } else {
		  cout << loc.get_fileline() << ": error: Can not assign"
		       << " non-array expression `" << *expr << "` to array."
		       << endl;
		  des->errors++;
		  return nullptr;
	    }
      } else {
	    expr_net = ident->elaborate_unpacked_net(des, scope);
      }

      if (!expr_net)
	    return nullptr;

      auto const &lval_dims = lval->unpacked_dims();
      auto const &expr_dims = expr_net->unpacked_dims();

      if (expr_dims.empty()) {
	    cerr << loc.get_fileline() << ": error: Can not assign"
	         << " non-array identifier `" << *expr << "` to array."
		 << endl;
	    des->errors++;
	    return nullptr;
      }

      if (!netrange_equivalent(lval_dims, expr_dims)) {
	    cerr << loc.get_fileline() << ": error: Unpacked dimensions"
		 << " are not compatible in array assignment." << endl;
	    des->errors++;
	    return nullptr;
      }

      if (!lval->net_type()->type_equivalent(expr_net->net_type())) {
	    cerr << loc.get_fileline() << ": error: Element types are not"
	         << " compatible in array assignment." << endl;
	    des->errors++;
	    return nullptr;
      }

      return expr_net;
}

void PGAssign::elaborate_unpacked_array_(Design*des, NetScope*scope, NetNet*lval,
					 const drive_strength_t &drive,
					 const delay_exprs_t &delays) const
{
      NetNet *rval_net = elaborate_unpacked_array(des, scope, *this, lval, pin(1));
      if (rval_net)
	    assign_unpacked_with_bufz(des, scope, lval, lval, rval_net, drive,
				      delays);
}

void PGBuiltin::calculate_gate_and_lval_count_(unsigned&gate_count,
                                               unsigned&lval_count) const
{
      switch (type()) {
	  case BUF:
	  case NOT:
	    if (pin_count() > 2) gate_count = pin_count() - 1;
	    else gate_count = 1;
            lval_count = gate_count;
	    break;
	  case PULLDOWN:
	  case PULLUP:
	    gate_count = pin_count();
            lval_count = gate_count;
	    break;
	  case TRAN:
	  case RTRAN:
	  case TRANIF0:
	  case TRANIF1:
	  case RTRANIF0:
	  case RTRANIF1:
	    gate_count = 1;
            lval_count = 2;
	    break;
	  default:
	    gate_count = 1;
            lval_count = 1;
	    break;
      }
}

NetNode* PGBuiltin::create_gate_for_output_(Design*des, NetScope*scope,
					    perm_string inst_name,
					    unsigned instance_width) const
{
      NetNode*gate = 0;

      switch (type()) {

	  case AND:
	    if (pin_count() < 2) {
		  cerr << get_fileline() << ": error: the AND "
			"primitive must have an input." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::AND, instance_width);
	    }
	    break;

	  case BUF:
	    if (pin_count() < 2) {
		  cerr << get_fileline() << ": error: the BUF "
			"primitive must have an input." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, 2,
		                      NetLogic::BUF, instance_width);
	    }
	    break;

	  case BUFIF0:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: the BUFIF0 "
			"primitive must have three arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
					  NetLogic::BUFIF0, instance_width);
	    }
	    break;

	  case BUFIF1:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: the BUFIF1 "
			"primitive must have three arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
					  NetLogic::BUFIF1, instance_width);
	    }
	    break;

	  case CMOS:
	    if (pin_count() != 4) {
		  cerr << get_fileline() << ": error: the CMOS "
			"primitive must have four arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::CMOS, instance_width);
	    }
	    break;

	  case NAND:
	    if (pin_count() < 2) {
		  cerr << get_fileline() << ": error: the NAND "
			"primitive must have an input." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::NAND, instance_width);
	    }
	    break;

	  case NMOS:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: the NMOS "
			"primitive must have three arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::NMOS, instance_width);
	    }
	    break;

	  case NOR:
	    if (pin_count() < 2) {
		  cerr << get_fileline() << ": error: the NOR "
			"primitive must have an input." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::NOR, instance_width);
	    }
	    break;

	  case NOT:
	    if (pin_count() < 2) {
		  cerr << get_fileline() << ": error: the NOT "
			"primitive must have an input." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, 2,
		                      NetLogic::NOT, instance_width);
	    }
	    break;

	  case NOTIF0:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: the NOTIF0 "
			"primitive must have three arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::NOTIF0, instance_width);
	    }
	    break;

	  case NOTIF1:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: the NOTIF1 "
			"primitive must have three arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::NOTIF1, instance_width);
	    }
	    break;

	  case OR:
	    if (pin_count() < 2) {
		  cerr << get_fileline() << ": error: the OR "
			"primitive must have an input." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::OR, instance_width);
	    }
	    break;

	  case RCMOS:
	    if (pin_count() != 4) {
		  cerr << get_fileline() << ": error: the RCMOS "
			"primitive must have four arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::RCMOS, instance_width);
	    }
	    break;

	  case RNMOS:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: the RNMOS "
			"primitive must have three arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::RNMOS, instance_width);
	    }
	    break;

	  case RPMOS:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: the RPMOS "
			"primitive must have three arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::RPMOS, instance_width);
	    }
	    break;

	  case PMOS:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: the PMOS "
			"primitive must have three arguments." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::PMOS, instance_width);
	    }
	    break;

	  case PULLDOWN:
	    gate = new NetLogic(scope, inst_name, 1,
				NetLogic::PULLDOWN, instance_width);
	    break;

	  case PULLUP:
	    gate = new NetLogic(scope, inst_name, 1,
				NetLogic::PULLUP, instance_width);
	    break;

	  case XNOR:
	    if (pin_count() < 2) {
		  cerr << get_fileline() << ": error: the XNOR "
			"primitive must have an input." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::XNOR, instance_width);
	    }
	    break;

	  case XOR:
	    if (pin_count() < 2) {
		  cerr << get_fileline() << ": error: the XOR "
			"primitive must have an input." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetLogic(scope, inst_name, pin_count(),
				      NetLogic::XOR, instance_width);
	    }
	    break;

	  case TRAN:
	    if (pin_count() != 2) {
		  cerr << get_fileline() << ": error: Pin count for "
		       << "tran device." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetTran(scope, inst_name, IVL_SW_TRAN,
		                     instance_width);
	    }
	    break;

	  case RTRAN:
	    if (pin_count() != 2) {
		  cerr << get_fileline() << ": error: Pin count for "
		       << "rtran device." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetTran(scope, inst_name, IVL_SW_RTRAN,
		                     instance_width);
	    }
	    break;

	  case TRANIF0:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: Pin count for "
		       << "tranif0 device." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetTran(scope, inst_name, IVL_SW_TRANIF0,
		                     instance_width);
	    }
	    break;

	  case RTRANIF0:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: Pin count for "
		       << "rtranif0 device." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetTran(scope, inst_name, IVL_SW_RTRANIF0,
		                     instance_width);
	    }
	    break;

	  case TRANIF1:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: Pin count for "
		       << "tranif1 device." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetTran(scope, inst_name, IVL_SW_TRANIF1,
		                     instance_width);
	    }
	    break;

	  case RTRANIF1:
	    if (pin_count() != 3) {
		  cerr << get_fileline() << ": error: Pin count for "
		       << "rtranif1 device." << endl;
		  des->errors += 1;
	    } else {
		  gate = new NetTran(scope, inst_name, IVL_SW_RTRANIF1,
		                     instance_width);
	    }
	    break;

	  default:
	    cerr << get_fileline() << ": internal error: unhandled "
		  "gate type." << endl;
	    des->errors += 1;
	    break;
      }

      return gate;
}

bool PGBuiltin::check_delay_count(Design*des) const
{
      switch (type()) {
	  case AND:
	  case NAND:
	  case OR:
	  case NOR:
	  case XOR:
	  case XNOR:
	  case BUF:
	  case NOT:
	    if (delay_count() > 2) {
		  cerr << get_fileline() << ": error: More than two delays "
		       << "given to a " << gate_name() << " gate." << endl;
		  des->errors += 1;
		  return true;
	    }
	    break;

	  case BUFIF0:
	  case NOTIF0:
	  case BUFIF1:
	  case NOTIF1:
	    if (delay_count() > 3) {
		  cerr << get_fileline() << ": error: More than three delays "
		       << "given to a " << gate_name() << " gate." << endl;
		  des->errors += 1;
		  return true;
	    }
	    break;

	  case NMOS:
	  case RNMOS:
	  case PMOS:
	  case RPMOS:
	  case CMOS:
	  case RCMOS:
	    if (delay_count() > 3) {
		  cerr << get_fileline() << ": error: More than three delays "
		       << "given to a " << gate_name() << " switch." << endl;
		  des->errors += 1;
		  return true;
	    }
	    break;

	  case TRAN:
	  case RTRAN:
	    if (delay_count() != 0) {
		  cerr << get_fileline() << ": error: A " << gate_name()
		       << " switch does not take any delays." << endl;
		  des->errors += 1;
		  return true;
	    }
	    break;

	  case TRANIF0:
	  case TRANIF1:
	    if (delay_count() > 2) {
		  cerr << get_fileline() << ": error: More than two delays "
		       << "given to a " << gate_name() << " switch." << endl;
		  des->errors += 1;
		  return true;
	    }
	    break;

	  case RTRANIF0:
	  case RTRANIF1:
	    if (delay_count() > 2) {
		  cerr << get_fileline() << ": error: More than two delays "
		       << "given to an " << gate_name() << " switch." << endl;
		  des->errors += 1;
		  return true;
	    }
	    break;

	  case PULLUP:
	  case PULLDOWN:
	    if (delay_count() != 0) {
		  cerr << get_fileline() << ": error: A " << gate_name()
		       << " source does not take any delays." << endl;
		  des->errors += 1;
		  return true;
	    }
	    break;

	  default:
	    cerr << get_fileline() << ": internal error: unhandled "
		  "gate type." << endl;
	    des->errors += 1;
	    return true;
	    break;
      }

      return false;
}

/*
 * Elaborate a Builtin gate. These normally get translated into
 * NetLogic nodes that reflect the particular logic function.
 */
void PGBuiltin::elaborate(Design*des, NetScope*scope) const
{
      unsigned instance_width = 1;
      perm_string name = get_name();

      if (name == "") name = scope->local_symbol();

	/* Calculate the array bounds and instance count for the gate,
	   as described in the Verilog source. If there is none, then
	   the count is 1, and high==low==0. */

      long low=0, high=0;
      unsigned array_count = calculate_array_size_(des, scope, high, low);
      if (array_count == 0) return;

      unsigned gate_count = 0, lval_count = 0;
      calculate_gate_and_lval_count_(gate_count, lval_count);

	/* Now we have a gate count. Elaborate the lval (output or
           bi-directional) expressions only. We do it early so that
           we can see if we can make wide gates instead of an array
           of gates. */

      vector<NetNet*>lval_sigs (lval_count);

      for (unsigned idx = 0 ; idx < lval_count ; idx += 1) {
	    if (pin(idx) == 0) {
		  cerr << get_fileline() << ": error: Logic gate port "
			"expressions are not optional." << endl;
		  des->errors += 1;
		  return;
	    }
	      // Normal gates cannot have variable output ports except for
	      // SystemVerilog. See: 1800-2023 section 10.3.2. Bi-directional
	      // (tran) gates can never have their output ports connected to
	      // a variable.
            if (lval_count > gate_count)
	          lval_sigs[idx] = pin(idx)->elaborate_bi_net(des, scope, false);
            else
	          lval_sigs[idx] = pin(idx)->elaborate_lnet(des, scope, gn_system_verilog());

	      // The only way this should return zero is if an error
	      // happened, so for that case just return.
	    if (lval_sigs[idx] == 0) {
		  cerr << get_fileline() << ": error: "
		       << "Failed to elaborate primitive output expression "
		       << scope_path(scope) << "." << *pin(idx) << "." << endl;
		  des->errors += 1;
		  return;
	    }

	      // For now, assume all the outputs are the same width.
	    ivl_assert(*this, idx == 0 || lval_sigs[idx]->vector_width() == lval_sigs[0]->vector_width());
      }

	/* Detect the special case that the l-value width exactly
	   matches the gate count. In this case, we will make a single
	   gate that has the desired vector width.

	   NOTE: This assumes that all the outputs have the same
	   width. For gates with 1 output, this is trivially true. */
      if (lval_sigs[0]->vector_width() == array_count) {
	    instance_width = array_count;
	    array_count = 1;

	    if (debug_elaborate && instance_width != 1)
		  cerr << get_fileline() << ": debug: PGBuiltin: "
			"Collapsed gate array into single wide "
			"(" << instance_width << ") instance." << endl;
      }

	/* Calculate the gate delays from the delay expressions
	   given in the source. For logic gates, the decay time
	   is meaningless because it can never go to high
	   impedance. However, the bufif devices can generate
	   'bz output, so we will pretend that anything can.

	   If only one delay value expression is given (i.e., #5
	   nand(foo,...)) then rise, fall and decay times are
	   all the same value. If two values are given, rise and
	   fall times are use, and the decay time is the minimum
	   of the rise and fall times. Finally, if all three
	   values are given, they are taken as specified. */

      if (check_delay_count(des)) return;
      delay_exprs_t delays;
      eval_delays(des, scope, delays, true);
      drive_strength_t drive = strength();

      struct attrib_list_t*attrib_list;
      unsigned attrib_list_n = 0;
      attrib_list = evaluate_attributes(attributes, attrib_list_n,
					des, scope);

	/* Allocate all the netlist nodes for the gates. */
      vector<NetNode*>cur (array_count*gate_count);

	/* Now make as many gates as the bit count dictates. Give each
	   a unique name, and set the delay times. */

      for (unsigned idx = 0 ;  idx < array_count*gate_count ;  idx += 1) {
	    unsigned array_idx = idx/gate_count;
	    unsigned gate_idx = idx%gate_count;

	    ostringstream tmp;
	    unsigned index = (low < high)? (low+array_idx) : (low-array_idx);

	    tmp << name << "<" << index << "." << gate_idx << ">";
	    perm_string inm = lex_strings.make(tmp.str());

	    cur[idx] = create_gate_for_output_(des, scope, inm, instance_width);
	    if (cur[idx] == 0)
		  return;

	    for (unsigned adx = 0 ;  adx < attrib_list_n ;  adx += 1)
		  cur[idx]->attribute(attrib_list[adx].key,
				      attrib_list[adx].val);

	      /* Set the delays and drive strength for all built in gates. */
	    cur[idx]->delay_times(delays);
	    cur[idx]->pin(0).drive(drive);

	    cur[idx]->set_line(*this);
	    des->add_node(cur[idx]);
      }


      delete[]attrib_list;

	/* The gates have all been allocated, this loop runs through
	   the parameters and attaches the ports of the objects. */

      for (unsigned idx = 0 ;  idx < pin_count() ;  idx += 1) {

	    PExpr*ex = pin(idx);
	    if (ex == 0) {
		  cerr << get_fileline() << ": error: Logic gate port "
		          "expressions are not optional." << endl;
		  des->errors += 1;
		  return;
	    }
	    NetNet*sig = 0;
	    if (idx < lval_count) {
		  sig = lval_sigs[idx];

	    } else {
                    // If this is an array, the port expression is required
                    // to be the exact width required (this will be checked
                    // later). But if this is a single instance, consensus
                    // is that we just take the LSB of the port expression.
		  NetExpr*tmp = elab_and_eval(des, scope, ex, is_array() ? -1 : 1);
                  if (tmp == 0)
                        continue;
                  if (!is_array() && tmp->expr_width() != 1)
                        tmp = new NetESelect(tmp, make_const_0(1), 1,
                                             IVL_SEL_IDX_UP);
		  sig = tmp->synthesize(des, scope, tmp);
		  delete tmp;
	    }

	    if (sig == 0)
		  continue;

	    ivl_assert(*this, sig);

	    if (array_count == 1) {
		    /* Handle the case where there is one gate that
		       carries the whole vector width. */

		  if (1 == sig->vector_width() && instance_width != 1) {

			ivl_assert(*this, sig->vector_width() == 1);
			NetReplicate*rep
			      = new NetReplicate(scope,
						 scope->local_symbol(),
						 instance_width,
						 instance_width);
			rep->set_line(*this);
			des->add_node(rep);
			connect(rep->pin(1), sig->pin(0));

			const netvector_t*osig_vec = new netvector_t(IVL_VT_LOGIC,
			                                             instance_width-1,0);
			sig = new NetNet(scope, scope->local_symbol(),
					 NetNet::WIRE, osig_vec);
			sig->set_line(*this);
			sig->local_flag(true);
			connect(rep->pin(0), sig->pin(0));

		  }

		  if (instance_width != sig->vector_width()) {

			cerr << get_fileline() << ": error: "
			     << "Expression width " << sig->vector_width()
			     << " does not match width " << instance_width
			     << " of logic gate array port " << idx+1
			     << "." << endl;
			des->errors += 1;
		  }

		    // There is only 1 instance, but there may be
		    // multiple outputs to that gate. That would
		    // potentially mean multiple actual gates.
		    // Although in Verilog proper a multiple
		    // output gate has only 1 input, this conditional
		    // handles gates with N outputs and M inputs.
		  if (idx < gate_count) {
			connect(cur[idx]->pin(0), sig->pin(0));
		  } else {
			for (unsigned dev = 0 ; dev < gate_count; dev += 1)
			      connect(cur[dev]->pin(idx-gate_count+1), sig->pin(0));
		  }

	    } else if (sig->vector_width() == 1) {

		    /* Handle the case where a single bit is connected
		       repetitively to all the instances. If idx is an
		       output port, connect it to all array_count
		       devices that have outputs at this
		       position. Otherwise, idx is an input to all
		       array_count*gate_count devices. */

		  if (idx < gate_count) {
			for (unsigned gdx = 0 ; gdx < array_count ; gdx += 1) {
			      unsigned dev = gdx*gate_count;
			      connect(cur[dev+idx]->pin(0), sig->pin(0));
			}
		  } else {
			unsigned use_idx = idx - gate_count + 1;
			for (unsigned gdx = 0 ;  gdx < cur.size() ;  gdx += 1)
			      connect(cur[gdx]->pin(use_idx), sig->pin(0));
		  }

	    } else if (sig->vector_width() == array_count) {

                    /* Bi-directional switches should get collapsed into
                       a single wide instance, so should never reach this
                       point. Check this is so, as the following code
                       doesn't handle bi-directional connections. */
                  ivl_assert(*this, lval_count == gate_count);

		    /* Handle the general case that each bit of the
		       value is connected to a different instance. In
		       this case, the output is handled slightly
		       different from the inputs. */
		  if (idx < gate_count) {
			NetConcat*cc = new NetConcat(scope,
						     scope->local_symbol(),
						     sig->vector_width(),
						     array_count);
			cc->set_line(*this);
			des->add_node(cc);

			  /* Connect the concat to the signal. */
			connect(cc->pin(0), sig->pin(0));

			  /* Connect the outputs of the gates to the concat. */
			for (unsigned gdx = 0 ;  gdx < array_count;  gdx += 1) {
			      unsigned dev = gdx*gate_count;
			      connect(cur[dev+idx]->pin(0), cc->pin(gdx+1));

			      const netvector_t*tmp2_vec = new netvector_t(IVL_VT_LOGIC);
			      NetNet*tmp2 = new NetNet(scope,
						       scope->local_symbol(),
						       NetNet::WIRE, tmp2_vec);
			      tmp2->set_line(*this);
			      tmp2->local_flag(true);
			      connect(cc->pin(gdx+1), tmp2->pin(0));
			}

		  } else for (unsigned gdx = 0 ;  gdx < array_count ;  gdx += 1) {
			  /* Use part selects to get the bits
			     connected to the inputs of out gate. */
			NetPartSelect*tmp1 = new NetPartSelect(sig, gdx, 1,
							   NetPartSelect::VP);
			tmp1->set_line(*this);
			des->add_node(tmp1);
			connect(tmp1->pin(1), sig->pin(0));
			const netvector_t*tmp2_vec = new netvector_t(sig->data_type());
			NetNet*tmp2 = new NetNet(scope, scope->local_symbol(),
						 NetNet::WIRE, tmp2_vec);
			tmp2->set_line(*this);
			tmp2->local_flag(true);
			connect(tmp1->pin(0), tmp2->pin(0));
			unsigned use_idx = idx - gate_count + 1;
			unsigned dev = gdx*gate_count;
			for (unsigned gdx2 = 0 ; gdx2 < gate_count ; gdx2 += 1)
			      connect(cur[dev+gdx2]->pin(use_idx), tmp1->pin(0));
		  }

	    } else {
		  cerr << get_fileline() << ": error: Gate count of " <<
			array_count << " does not match net width of " <<
			sig->vector_width() << " at pin " << idx << "."
		       << endl;
		  des->errors += 1;
	    }

      }

}

NetNet*PGModule::resize_net_to_port_(Design*des, NetScope*scope,
				     NetNet*sig, unsigned port_wid,
				     NetNet::PortType dir, bool as_signed) const
{
      ivl_assert(*this, dir != NetNet::NOT_A_PORT);
      ivl_assert(*this, dir != NetNet::PIMPLICIT);

      const netvector_t*tmp_type = new netvector_t(IVL_VT_LOGIC, port_wid-1, 0);
      NetNet*tmp = new NetNet(scope, scope->local_symbol(),
			      NetNet::WIRE, tmp_type);
      tmp->local_flag(true);
      tmp->set_line(*this);

	// Handle the special case of a bi-directional part
	// select. Create a NetTran(VP) instead of a uni-directional
	// NetPartSelect node.
      if (dir == NetNet::PINOUT) {
	    unsigned wida = sig->vector_width();
	    unsigned widb = tmp->vector_width();
	    bool part_b = widb < wida;
	      // This needs to pad the value!
	      // Also delete the inout specific warning when this is fixed.
	      // It is located just before this routine is called.
	    NetTran*node = new NetTran(scope, scope->local_symbol(),
				       part_b? wida : widb,
				       part_b? widb : wida,
				       0);
	    if (part_b) {
		  connect(node->pin(0), sig->pin(0));
		  connect(node->pin(1), tmp->pin(0));
	    } else {
		  connect(node->pin(0), tmp->pin(0));
		  connect(node->pin(1), sig->pin(0));
	    }

	    node->set_line(*this);
	    des->add_node(node);

	    return tmp;
      }

      unsigned pwidth = tmp->vector_width();
      unsigned swidth = sig->vector_width();
      switch (dir) {
	  case NetNet::POUTPUT:
	    if (pwidth > swidth) {
		  NetPartSelect*node = new NetPartSelect(tmp, 0, swidth,
					   NetPartSelect::VP);
		  connect(node->pin(0), sig->pin(0));
		  des->add_node(node);
	    } else {
		  NetNet*osig;
		  if (as_signed) {
			osig = pad_to_width_signed(des, tmp, swidth, *this);
		  } else {
			osig = pad_to_width(des, tmp, swidth, *this);
		  }
		  connect(osig->pin(0), sig->pin(0));
	    }
	    break;

	  case NetNet::PINPUT:
	    if (pwidth > swidth) {
		  delete tmp;
		  if (as_signed) {
			tmp = pad_to_width_signed(des, sig, pwidth, *this);
		  } else {
			tmp = pad_to_width(des, sig, pwidth, *this);
		  }
	    } else {
		  NetPartSelect*node = new NetPartSelect(sig, 0, pwidth,
					   NetPartSelect::VP);
		  connect(node->pin(0), tmp->pin(0));
		  des->add_node(node);
	    }
	    break;

	  case NetNet::PINOUT:
	    ivl_assert(*this, 0);
	    break;

	  case NetNet::PREF:
	    ivl_assert(*this, 0);
	    break;

	  default:
	    ivl_assert(*this, 0);
      }

      return tmp;
}

static bool need_bufz_for_input_port(const vector<NetNet*>&prts,
                                      const NetNet*sig, const Module*mod)
{
      if (prts.empty()) return false;
      if (prts[0]->port_type() != NetNet::PINPUT) return false;
      if (prts[0]->pin(0).nexus()->drivers_present()) return true;

      // A tied pair of inputs can make vlog95 emit an instance-specific
      // module name that no longer matches the SDF CELLTYPE. Keep the
      // second formal distinct until the translated source is compiled.
      // Restrict this to scalar connections on leaf cells. An upward
      // reference, for example, can need a different path in each body.
      if (!preserve_specify_inputs || !gn_specify_blocks_flag ||
          (mod->specify_paths.empty() && mod->timing_checks.empty()) ||
          mod->has_hierarchical_name || !mod->param_names.empty() ||
          !mod->generate_schemes.empty() ||
          prts.size() != 1 || prts[0]->vector_width() != 1 ||
          prts[0]->data_type() != IVL_VT_LOGIC ||
          sig->vector_width() != 1 || sig->data_type() != IVL_VT_LOGIC)
            return false;

      const NetScope*scope = prts[0]->scope();
      if (!scope->instance_arrays.empty() || sig->pins_are_virtual())
            return false;
      const Nexus*source = sig->pin(0).nexus();
      if (!source) return false;
      for (unsigned idx = 0; idx < scope->module_port_nets(); idx++) {
            const NetNet*prev = scope->module_port_net(idx);
            if (prev != prts[0] && prev->port_type() == NetNet::PINPUT &&
                !prev->unpacked_dimensions() && !prev->pins_are_virtual() &&
                prev->pin(0).nexus() == source)
                  return true;
      }
      return false;
}

/*
 * Convert a wire or tri to a tri0 or tri1 as needed to make
 * an unconnected drive pull for floating inputs.
 */
static void convert_net(Design*des, const LineInfo *line,
                        NetNet *net, NetNet::Type type)
{
	// If the types already match just return.
      if (net->type() == type) return;

	// We can only covert a wire or tri to have a default pull.
      if (net->type() == NetNet::WIRE || net->type() == NetNet::TRI) {
	    net->type(type);
	    return;
      }

	// We may have to support this at some point in time!
      cerr << line->get_fileline() << ": sorry: Can not pull floating "
              "input type '" << net->type() << "'." << endl;
      des->errors += 1;
}

static void apply_unconnected_drive(Design*des, const LineInfo&loc,
				    NetNet*port, Module::UCDriveType drive)
{
      switch (drive) {
	  case Module::UCD_PULL0:
	    convert_net(des, &loc, port, NetNet::TRI0);
	    break;
	  case Module::UCD_PULL1:
	    convert_net(des, &loc, port, NetNet::TRI1);
	    break;
	  case Module::UCD_NONE:
	    break;
      }
}

static void warn_dangling_input_port(const LineInfo&loc, const Module*rmod,
				     unsigned idx, perm_string port_name)
{
      cerr << loc.get_fileline() << ": warning: "
	   << "Instantiating module " << rmod->mod_name()
	   << " with dangling input port "
	   << (idx+1) << " (" << port_name;
      switch (rmod->uc_drive) {
	  case Module::UCD_PULL0:
	    cerr << ") pulled low." << endl;
	    break;
	  case Module::UCD_PULL1:
	    cerr << ") pulled high." << endl;
	    break;
	  case Module::UCD_NONE:
	    cerr << ") floating." << endl;
	    break;
      }
}

static void coerce_port_direction(Design*des, NetScope*scope,
				  NetNet*port, const PExpr*expr)
{
      if ((port->port_type() == NetNet::PINPUT) &&
	  (port->type() != NetNet::REG) &&
	  port->pin(0).nexus()->drivers_present() &&
	  expr->is_collapsible_net(des, scope, port->port_type())) {
	    port->port_type(NetNet::PINOUT);

	    cerr << expr->get_fileline() << ": warning: input port "
		 << port->name() << " is coerced to inout." << endl;
      }

      if ((port->port_type() == NetNet::POUTPUT) &&
	  (port->type() != NetNet::REG) &&
	  port->pin(0).nexus()->has_floating_input() &&
	  expr->is_collapsible_net(des, scope, port->port_type())) {
	    port->port_type(NetNet::PINOUT);

	    cerr << expr->get_fileline() << ": warning: output port "
		 << port->name() << " is coerced to inout." << endl;
      }
}

static void isolate_and_connect(Design*des, NetScope*scope, const PGModule*mod,
				NetNet*port, NetNet*sig, NetNet::PortType ptype, int idx = -1)
{
      switch (ptype) {
	  case NetNet::POUTPUT:
	    {
		  NetBUFZ*tmp = new NetBUFZ(scope, scope->local_symbol(),
					    sig->vector_width(), true, idx);
		  tmp->set_line(*mod);
		  des->add_node(tmp);
		  connect(tmp->pin(1), port->pin(0));
		  connect(tmp->pin(0), sig->pin(0));
	    }
	    break;
	  case NetNet::PINOUT:
	    {
		  NetTran*tmp = new NetTran(scope, scope->local_symbol(),
					    sig->vector_width(),
					    sig->vector_width(), 0);
		  tmp->set_line(*mod);
		  des->add_node(tmp);
		  connect(tmp->pin(1), port->pin(0));
		  connect(tmp->pin(0), sig->pin(0));
	    }
	    break;
	  default:
	    ivl_assert(*mod, 0);
	    break;
      }
}

void elaborate_unpacked_port(Design *des, NetScope *scope, NetNet *port_net,
			     PExpr *expr, NetNet::PortType port_type,
			     const Module *mod, unsigned int port_idx)
{
      if (port_type == NetNet::POUTPUT && !dynamic_cast<PEIdent*> (expr)) {
	    perm_string port_name = mod->get_port_name(port_idx);
	    cerr << expr->get_fileline() << ": error: Output port expression"
	            " must support a continuous assignment." << endl;
	    cerr << expr->get_fileline() << ":      : Port "
	         << port_idx + 1 << " (" << port_name << ") of "
	         << mod->mod_name() << " is connected to " << *expr << endl;
	    des->errors += 1;
	    return;
      }

      NetNet *expr_net = elaborate_unpacked_array(des, scope, *expr, port_net,
						  expr);
      if (!expr_net) {
	    perm_string port_name = mod->get_port_name(port_idx);
	    cerr << expr->get_fileline() << ":      : Port "
		<< port_idx+1 << " (" << port_name << ") of "
	        << mod->mod_name() << " is connected to "
	        << *expr << endl;

	    return;
      }

      ivl_assert(*port_net, expr_net->pin_count() == port_net->pin_count());
      if (port_type == NetNet::POUTPUT) {
	    // elaborate_unpacked_array normally elaborates a RHS expression
	    // so does not perform this check.
	    if (gn_var_can_be_uwire() && (expr_net->type() == NetNet::REG)) {
		  if (expr_net->is_proc_assigned()) {
			perm_string port_name = mod->get_port_name(port_idx);
			cerr << expr->get_fileline() << ": error: "
				"Cannot connect port '" << port_name
			     << "' to variable '" << expr_net->name()
			     << "'. This conflicts with a procedural "
				"assignment." << endl;
			des->errors += 1;
			return;
		  }
		  expr_net->type(NetNet::UNRESOLVED_WIRE);
	    }
	    assign_unpacked_with_bufz(des, scope, port_net, expr_net, port_net);
      } else
	    assign_unpacked_with_bufz(des, scope, port_net, port_net, expr_net);
}

bool PGModule::match_module_ports_(Design*des, const Module*rmod,
				   NetScope*scope,
				   vector<PExpr*>&pins,
				   vector<bool>&pins_fromwc,
				   vector<bool>&pins_is_explicitly_not_connected) const
{
	// If the instance has a pins_ member, then we know we are
	// binding by name. Therefore, make up a pins array that
	// reflects the positions of the named ports.
      if (pins_) {
	    unsigned nexp = rmod->port_count();
	    bool seen_wildcard = false;

	      // Scan the bindings, matching them with port names.
	    for (unsigned idx = 0 ;  idx < npins_ ;  idx += 1) {
		    // Handle wildcard named port.
		  if (pins_[idx].name[0] == '*') {
			if (seen_wildcard) {
			      cerr << get_fileline() << ": error: "
			           << "Wildcard port connection already specified."
			           << endl;
			      des->errors += 1;
			      continue;
			}
			seen_wildcard = true;
			const auto &wildcard = pins_[idx];
			for (unsigned j = 0 ; j < nexp ; j += 1) {
			      if (rmod->ports[j] && !pins[j] && !pins_is_explicitly_not_connected[j]) {
				    pins_fromwc[j] = true;
				    pform_name_t path_;
				    path_.push_back(name_component_t(rmod->ports[j]->name));
				    symbol_search_results sr;
				    symbol_search(&wildcard, des, scope, path_,
						  wildcard.lexical_pos(), &sr);
				    if (sr.net != 0 ||
					(rmod->ports[j]->is_interface_port() &&
					 sr.is_scope() && sr.scope->is_interface())) {
					  pins[j] = new PEIdent(
						rmod->ports[j]->name,
						wildcard.lexical_pos(), true);
					  pins[j]->set_line(wildcard);
				    }
			      }
			}
			continue;
		  }

		    // Given a binding, look at the module port names
		    // for the position that matches the binding name.
		  unsigned pidx = rmod->find_port(pins_[idx].name);

		    // If the port name doesn't exist, the find_port
		    // method will return the port count. Detect that
		    // as an error.
		  if (pidx == nexp) {
			cerr << get_fileline() << ": error: port ``" <<
			      pins_[idx].name << "'' is not a port of "
			     << get_name() << "." << endl;
			des->errors += 1;
			continue;
		  }

		    // If I am overriding a wildcard port, delete and
		    // override it.
		  if (pins_fromwc[pidx]) {
			delete pins[pidx];
			pins_fromwc[pidx] = false;

		    // An explicit binding is recorded by either an
		    // expression or the explicitly unconnected flag.
		  } else if (pins[pidx] || pins_is_explicitly_not_connected[pidx]) {
			cerr << get_fileline() << ": error: port ``" <<
			      pins_[idx].name << "'' already bound." <<
			      endl;
			des->errors += 1;
			continue;
		  }

		    // OK, do the binding by placing the expression in
		    // the right place.
		  pins[pidx] = pins_[idx].parm;
		  if (!pins[pidx])
			pins_is_explicitly_not_connected[pidx] = true;
	    }

      } else if (pin_count() == 0) {
	      /* Handle the special case that no ports are
		 connected. It is possible that this is an empty
		 connect-by-name list, so we'll allow it and assume
		 that is the case. */
	    for (unsigned idx = 0 ;  idx < rmod->port_count() ;  idx += 1)
		  pins[idx] = 0;

      } else {
	      /* Otherwise, this is a positional list of port
		 connections. Use as many ports as provided. Trailing
		 missing ports will be left unconnect or use the default
		 value if one is available. */
	    if (pin_count() > rmod->port_count()) {
		  cerr << get_fileline() << ": error: Wrong number "
			"of ports. Expecting at most " << rmod->port_count() <<
			", got " << pin_count() << "."
		       << endl;
		  des->errors += 1;
		  return false;
	    }

	    std::copy(get_pins().begin(), get_pins().end(), pins.begin());
      }

      return true;
}

struct interface_actual_scope_t {
      interface_actual_scope_t() : scope(nullptr), modport(nullptr) { }

      NetScope*scope;
      const PModport*modport;
      perm_string display_name;
};

struct interface_actual_array_t {
      std::map<long,NetScope::interface_port_alias_t> elements;
      perm_string display_name;
};

static long interface_array_index(unsigned idx, long left, long right)
{
      long low = left < right ? left : right;
      long high = left < right ? right : left;
      return low < high ? low + idx : low - idx;
}

static bool interface_formal_range(const Module::port_t*port,
				   Design*des, NetScope*scope,
				   const LineInfo*li,
				   long&left, long&right,
				   unsigned&count)
{
      if (!port->interface_unpacked_dimensions) {
	    left = 0;
	    right = 0;
	    count = 1;
	    return true;
      }

      if (port->interface_unpacked_dimensions->size() != 1) {
	    cerr << li->get_fileline() << ": sorry: Interface port `"
		 << port->name << "' uses a multidimensional array, which "
		    "is not supported." << endl;
	    des->errors += 1;
	    return false;
      }

      if (!evaluate_range(des, scope, li,
			  port->interface_unpacked_dimensions->front(),
			  left, right))
	    return false;

      count = left > right ? left - right + 1 : right - left + 1;
      return true;
}

static bool resolve_interface_actual_scope(const PExpr*actual,
					   NetScope*parent_scope,
					   Design*des,
					   interface_actual_scope_t&res)
{
      res = interface_actual_scope_t();

      const PEIdent*actual_ident = dynamic_cast<const PEIdent*>(actual);
      if (!actual_ident || actual_ident->path().is_scoped() ||
	  actual_ident->path().name.size() != 1 ||
	  actual_ident->path().name.front().index.size() > 1) {
	    return false;
      }

      const name_component_t&comp = actual_ident->path().name.front();
      res.display_name = comp.name;

      if (!comp.index.empty()) {
	    if (comp.index.front().sel != index_component_t::SEL_BIT) {
		  cerr << actual->get_fileline() << ": sorry: Interface array "
		       << "slice actuals are not supported." << endl;
		  des->errors += 1;
		  return true;
	    }

	    bool error_flag = false;
	    hname_t actual_name = eval_path_component(des, parent_scope,
						      comp, error_flag);
	    if (error_flag)
		  return true;

	    if (NetScope*child = parent_scope->child(actual_name))
		  res.scope = child;
	    else if (actual_name.has_numbers()) {
		  const NetScope::interface_port_alias_t*alias =
			parent_scope->find_interface_port_alias_element(
			      comp.name, actual_name.peek_number(0));
		  if (alias) {
			res.scope = alias->actual_scope;
			res.modport = alias->modport;
		  }
	    }

	    if (!res.scope) {
		  symbol_search_results sr;
		  symbol_search(actual, des, parent_scope, actual_ident->path(),
				actual_ident->lexical_pos(), &sr);
		  if (sr.is_scope())
			res.scope = sr.scope;
		  if (sr.through_interface_alias())
			res.modport = sr.interface_alias_modport;
	    }

	    return true;
      }

      symbol_search_results sr;
      symbol_search(actual, des, parent_scope, actual_ident->path(),
		    actual_ident->lexical_pos(), &sr);

      if (sr.is_scope())
	    res.scope = sr.scope;
      if (sr.through_interface_alias())
	    res.modport = sr.interface_alias_modport;
      else if (NetScope*child = parent_scope->child(hname_t(res.display_name)))
	    res.scope = child;
      else if (const NetScope::interface_port_alias_t*alias =
	       parent_scope->find_interface_port_alias(res.display_name)) {
	    res.scope = alias->actual_scope;
	    res.modport = alias->modport;
      }

      return true;
}

static bool resolve_interface_actual_array(const PExpr*actual,
					   Design*des,
					   NetScope*parent_scope,
					   interface_actual_array_t&res)
{
      res = interface_actual_array_t();

      const PEIdent*actual_ident = dynamic_cast<const PEIdent*>(actual);
      if (!actual_ident || actual_ident->path().is_scoped() ||
	  actual_ident->path().name.size() != 1 ||
	  !actual_ident->path().name.front().index.empty())
	    return false;

      perm_string name = actual_ident->path().name.front().name;
      res.display_name = name;

      for (NetScope*scope = parent_scope ; scope ; scope = scope->parent()) {
	    auto arr = scope->instance_arrays.find(name);
	    if (arr != scope->instance_arrays.end()) {
		  for (unsigned idx = 0 ; idx < arr->second.size() ; idx += 1) {
			NetScope*inst = arr->second[idx];
			if (!inst)
			      return false;
			hname_t hname = inst->fullname();
			if (!hname.has_numbers())
			      return false;
			res.elements[hname.peek_number(0)] =
			      NetScope::interface_port_alias_t(inst, nullptr);
		  }
		  return true;
	    }

	    scope->bind_interface_port(des, name, true);
	    const map<long,NetScope::interface_port_alias_t>*alias_arr =
		  scope->find_interface_port_alias_array(name);
	    if (alias_arr) {
		  res.elements = *alias_arr;
		  return true;
	    }
      }

      return false;
}

/*
 * Find the expression that this instance connects to a port of the module.
 * This is the same rule that match_module_ports_ uses. If the port is
 * connected by the .* wildcard, then return null and set the wildcard.
 */
const PExpr* PGModule::find_port_actual_(const Module*rmod, unsigned idx,
					 const named_pexpr_t*&wildcard) const
{
      wildcard = nullptr;

      if (!pins_)
	    return idx < pin_count() ? pin(idx) : nullptr;

      const named_pexpr_t*found_wildcard = nullptr;
      for (unsigned pdx = 0 ;  pdx < npins_ ;  pdx += 1) {
	    if (pins_[pdx].name == rmod->get_port_name(idx))
		  return pins_[pdx].parm;
	    if (pins_[pdx].name[0] == '*')
		  found_wildcard = &pins_[pdx];
      }

      wildcard = found_wildcard;
      return nullptr;
}

bool PGModule::interface_port_is_pending(const Module*rmod, unsigned idx,
					 const NetScope*instance_scope) const
{
      perm_string name;
      const named_pexpr_t*wildcard;
      const PExpr*actual = find_port_actual_(rmod, idx, wildcard);
      if (wildcard)
	    name = rmod->get_port_name(idx);
      else if (auto ident = dynamic_cast<const PEIdent*>(actual))
	    name = peek_head_name(ident->path());
      else
	    return false;

	// Look for the instance the same way that symbol_search does. The
	// gate names of a scope are known before the instances are elaborated.
      for (const NetScope*scope = instance_scope->parent() ; scope
		 ; scope = scope->parent()) {
	    if (scope->child_byname(name) || scope->is_interface_port(name))
		  return false;
	    if (scope->gate_name_is_visible(name, UINT_MAX))
		  return true;
	    if (scope->type() == NetScope::MODULE && !scope->nested_module())
		  return false;
      }

      return false;
}

bool PGModule::bind_interface_port(Design*des, const Module*rmod, unsigned idx,
				   NetScope*instance_scope) const
{
      const Module::port_t*port = rmod->get_port_info(idx);
      ivl_assert(*this, port && port->is_interface_port());
      NetScope*parent_scope = instance_scope->parent();

      const named_pexpr_t*wildcard;
      const PExpr*actual_expr = find_port_actual_(rmod, idx, wildcard);

      unique_ptr<PEIdent> wildcard_expr;
      if (wildcard) {
	    pform_name_t path;
	    path.push_back(name_component_t(port->name));
	    symbol_search_results sr;
	    symbol_search(wildcard, des, parent_scope, path,
			  wildcard->lexical_pos(), &sr);
	    if (sr.net || (sr.is_scope() && sr.scope->is_interface())) {
		  wildcard_expr.reset(new PEIdent(port->name,
						  wildcard->lexical_pos(),
						  true));
		  wildcard_expr->set_line(*wildcard);
		  actual_expr = wildcard_expr.get();
	    }
      }

      if (!actual_expr) {
	    cerr << get_fileline() << ": error: Interface port `"
		 << port->name << "' of module " << rmod->mod_name()
		 << " is not connected." << endl;
	    des->errors += 1;
	    return false;
      }

      long formal_left = 0;
      long formal_right = 0;
      unsigned formal_count = 1;
      if (!interface_formal_range(port, des, instance_scope, actual_expr,
				  formal_left, formal_right, formal_count)) {
	    return false;
      }
      bool formal_is_array = port->interface_unpacked_dimensions != nullptr;

      interface_formal_port_t formal;
      resolve_interface_formal_port(actual_expr, des, port, formal, false);
      if (!formal.module)
	    return true;

      if (formal_is_array) {
	    interface_actual_array_t actual_array;
	    if (!resolve_interface_actual_array(actual_expr, des, parent_scope, actual_array)) {
		  cerr << actual_expr->get_fileline() << ": error: Interface "
		       << "array port `" << port->name << "' must be "
			  "connected to an interface instance array." << endl;
		  des->errors += 1;
		  return false;
	    }

	    if (actual_array.elements.size() != formal_count) {
		  cerr << actual_expr->get_fileline() << ": error: Interface "
		       << "array port `" << port->name << "' expects "
		       << formal_count << " element(s) but actual `"
		       << actual_array.display_name << "' has "
		       << actual_array.elements.size() << " element(s)." << endl;
		  des->errors += 1;
		  return false;
	    }

	    unsigned pos = 0;
	    bool array_ok = true;
	    for (auto cur = actual_array.elements.begin()
		   ; cur != actual_array.elements.end() ; ++cur, ++pos) {
		  NetScope*actual_scope = cur->second.actual_scope;
		  if (!actual_scope || !actual_scope->is_interface()) {
			cerr << actual_expr->get_fileline() << ": error: Actual "
			     << "element for interface array port `"
			     << port->name << "' is not an interface instance." << endl;
			des->errors += 1;
			array_ok = false;
			continue;
		  }

		  if (actual_scope->module_name() != formal.module->mod_name()) {
			cerr << actual_expr->get_fileline() << ": error: Interface "
			     << "array port `" << port->name
			     << "' expects interface type `" << port->interface_type
			     << "' but actual `" << actual_array.display_name
			     << "' has element type `" << actual_scope->module_name()
			     << "'." << endl;
			des->errors += 1;
			array_ok = false;
			continue;
		  }

		  if (cur->second.modport && formal.modport &&
		      cur->second.modport->name() != formal.modport->name()) {
			cerr << actual_expr->get_fileline() << ": error: Interface "
			     << "array port `" << port->name
			     << "' cannot forward actual `" << actual_array.display_name
			     << "' restricted by modport `" << cur->second.modport->name()
			     << "' to formal modport `" << formal.modport->name()
			     << "'." << endl;
			des->errors += 1;
			array_ok = false;
			continue;
		  }

		  const PModport*modport = formal.modport?
			formal.modport : cur->second.modport;
		  long formal_index = interface_array_index(pos, formal_left, formal_right);
		  instance_scope->add_interface_port_alias_element(
			port->name, formal_index, actual_scope, modport);
	    }

	    return array_ok;
      }

      interface_actual_scope_t actual;
      if (!resolve_interface_actual_scope(actual_expr, parent_scope, des, actual)) {
	    cerr << actual_expr->get_fileline() << ": error: Interface port `"
		 << port->name << "' must be connected to a simple "
		    "interface instance name." << endl;
	    des->errors += 1;
	    return false;
      }

      if (!actual.scope || !actual.scope->is_interface()) {
	    cerr << actual_expr->get_fileline() << ": error: Actual for "
		    "interface port `" << port->name
		 << "' is not an interface instance." << endl;
	    des->errors += 1;
	    return false;
      }

      if (actual.scope->module_name() != formal.module->mod_name()) {
	    cerr << actual_expr->get_fileline() << ": error: Interface port `"
		 << port->name << "' expects interface type `"
		 << port->interface_type << "' but actual `" << actual.display_name
		 << "' has type `" << actual.scope->module_name() << "'." << endl;
	    des->errors += 1;
	    return false;
      }

      if (actual.modport && formal.modport &&
	  actual.modport->name() != formal.modport->name()) {
	    cerr << actual_expr->get_fileline() << ": error: Interface port `"
		 << port->name << "' cannot forward actual `" << actual.display_name
		 << "' restricted by modport `" << actual.modport->name()
		 << "' to formal modport `" << formal.modport->name()
		 << "'." << endl;
	    des->errors += 1;
	    return false;
      }

      const PModport*modport = formal.modport? formal.modport : actual.modport;
      instance_scope->add_interface_port_alias(port->name, actual.scope,
					      modport);
      return true;
}

bool PGModule::bind_interface_ports_(Design*des, const Module*rmod,
				     NetScope*instance_scope) const
{
      bool flag = true;

      for (unsigned idx = 0 ; idx < rmod->port_count() ; idx += 1) {
	    const Module::port_t*port = rmod->get_port_info(idx);
	    if (!port || !port->is_interface_port())
		  continue;

	    if (!instance_scope->bind_interface_port(des, port->name, false))
		  flag = false;
      }

      return flag;
}

/*
 * Instantiate a module by recursively elaborating it. Set the path of
 * the recursive elaboration so that signal names get properly
 * set. Connect the ports of the instantiated module to the signals of
 * the parameters. This is done with BUFZ gates so that they look just
 * like continuous assignment connections.
 */
void PGModule::elaborate_mod_(Design*des, const Module*rmod, NetScope*scope) const
{

      ivl_assert(*this, scope);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: Instantiate module "
		 << rmod->mod_name() << " with instance name "
		 << get_name() << " in scope " << scope_path(scope) << endl;
      }

	// This is the array of pin expressions, shuffled to match the
	// order of the declaration. If the source instantiation uses
	// bind by order, this is the same as the source list. Otherwise,
	// the source list is rearranged by name binding into this list.
      vector<PExpr*>pins (rmod->port_count());
      vector<bool>pins_fromwc (rmod->port_count(), false);
      vector<bool>pins_is_explicitly_not_connected (rmod->port_count(), false);

      if (!match_module_ports_(des, rmod, scope, pins, pins_fromwc,
			       pins_is_explicitly_not_connected))
	    return;

	// Elaborate these instances of the module. The recursive
	// elaboration causes the module to generate a netlist with
	// the ports represented by NetNet objects. I will find them
	// later.

      NetScope::scope_vec_t&instance = scope->instance_arrays[get_name()];
      if (debug_elaborate) cerr << get_fileline() << ": debug: start "
	    "recursive elaboration of " << instance.size() << " instance(s) of " <<
	    get_name() << "..." << endl;
      for (unsigned inst = 0 ;  inst < instance.size() ;  inst += 1) {
	    rmod->elaborate(des, instance[inst]);
	    instance[inst]->set_num_ports( rmod->port_count() );
      }
      if (debug_elaborate) cerr << get_fileline() << ": debug: ...done." << endl;


	// Now connect the ports of the newly elaborated designs to
	// the expressions that are the instantiation parameters. Scan
	// the pins, elaborate the expressions attached to them, and
	// bind them to the port of the elaborated module.

	// This can get rather complicated because the port can be
	// unconnected (meaning an empty parameter is passed) connected
	// to a concatenation, or connected to an internally
	// unconnected port.

      for (unsigned idx = 0 ;  idx < pins.size() ;  idx += 1) {
	    bool using_default = false;

	    perm_string port_name = rmod->get_port_name(idx);
	    const Module::port_t*port_info = rmod->get_port_info(idx);
	    if (port_info && port_info->is_interface_port()) {
		  for (unsigned inst = 0 ;  inst < instance.size() ;  inst += 1)
			instance[inst]->add_module_port_info(idx, port_name,
							    PortType::PIMPLICIT, 0);
		  continue;
	    }

	      // Substitute the default for an omitted input connection,
	      // but leave an explicit empty named connection unconnected.
	      // The parser only allows defaults for input ports.
	    if (pins[idx] == nullptr && !pins_is_explicitly_not_connected[idx]) {
		  PExpr*default_value = rmod->get_port_default_value(idx);
		  if (default_value) {
			pins[idx] = default_value;
			using_default = true;
		  }
	    }

	    if (pins[idx] == nullptr && pins_fromwc[idx]) {
		  cerr << get_fileline() << ": error: Wildcard named "
		          "port connection (.*) did not find a matching "
		          "identifier for port " << (idx+1) << " ("
		       << port_name << ")." << endl;
		  des->errors += 1;
		  return;
	    }

	      // Inside the module, the port connects zero or more signals
	      // that were already elaborated. List all those signals
	      // and the NetNet equivalents, for all the instances.
	    vector<PEIdent*> mport = rmod->get_port(idx);
	    vector<NetNet*>  prts (mport.size() * instance.size());

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": debug: " << get_name()
		       << ": Port " << (idx+1) << " (" << port_name
		       << ") has " << prts.size() << " sub-ports." << endl;
	    }

	      // Count the internal vector bits of the port.
	    unsigned prts_vector_width = 0;


	      // The input expression is normally elaborated in the calling
	      // scope, except when the defult expression is used which is
	      // elaborated in the instance scope.
	    vector<NetScope*> elab_scope_inst(instance.size());
	    for (unsigned inst = 0 ;  inst < instance.size() ;  inst += 1) {
		  elab_scope_inst[inst] = scope;
		    // Scan the instances from MSB to LSB. The port
		    // will be assembled in that order as well.
		  NetScope*inst_scope = instance[instance.size()-inst-1];
		  if (using_default) elab_scope_inst[inst] = inst_scope;

		  unsigned int prt_vector_width = 0;
		  PortType::Enum ptype = PortType::PIMPLICIT;
		    // Scan the module sub-ports for this instance...
		    // (Sub-ports are concatenated ports that form the
		    // single port for the instance. This is not a
		    // commonly used feature.)
		  for (unsigned ldx = 0 ;  ldx < mport.size() ;  ldx += 1) {
			unsigned lbase = inst * mport.size();
			const PEIdent*pport = mport[ldx];
			ivl_assert(*this, pport);
			NetNet *netnet = pport->elaborate_subport(des, inst_scope);
			prts[lbase + ldx] = netnet;
			if (netnet == 0)
			      continue;

			ivl_assert(*this, netnet);
			unsigned port_width = netnet->vector_width() * netnet->pin_count();
			prts_vector_width += port_width;
			prt_vector_width += port_width;
			ptype = PortType::merged(netnet->port_type(), ptype);
		  }
		  inst_scope->add_module_port_info(idx, port_name, ptype, prt_vector_width,
                                                mport.size() == 1 ? prts[inst] : nullptr);
	    }

	      // If I find that the port is unconnected inside the
	      // module, then there is nothing to connect. Skip the
	      // argument.
	    if (prts_vector_width == 0) {
		  continue;
	    }

	    if (pins[idx] == nullptr) {
		  bool has_input = false;
		  for (auto*port : prts) {
			if (port == nullptr ||
			    port->port_type() != NetNet::PINPUT) {
			      continue;
			}
			has_input = true;
			apply_unconnected_drive(des, *this, port,
						rmod->uc_drive);
		  }

		  if (has_input && warn_portbinding) {
			warn_dangling_input_port(*this, rmod, idx,
						 port_name);
		  }
		  continue;
	    }

	      // We know by design that each instance has the same
	      // width port. Therefore, the prts_pin_count must be an
	      // even multiple of the instance count.
	    ivl_assert(*this, prts_vector_width % instance.size() == 0);

	    for (auto*port : prts) {
		  if (port == nullptr) continue;
		  coerce_port_direction(des, scope, port, pins[idx]);
	    }

	      // Elaborate the expression that connects to the
	      // module[s] port. sig is the thing outside the module
	      // that connects to the port.

	    NetNet*sig = 0;
	    NetNet::PortType ptype;
	    if (prts.empty()) {
		  ptype = NetNet::NOT_A_PORT;
	    } else {
		  ptype = NetNet::PIMPLICIT;
		  for (const auto*port : prts) {
			ptype = PortType::merged(ptype, port->port_type());
		  }
	    }
	    if (prts.empty() || (ptype == NetNet::PINPUT)) {

		    // Special case: If the input port is an unpacked
		    // array, then there should be no sub-ports and
		    // the r-value expression is processed
		    // differently.
		  if (!prts.empty() && prts[0]->unpacked_dimensions() > 0) {
			ivl_assert(*this, prts.size()==1);
			elaborate_unpacked_port(des, scope, prts[0], pins[idx],
						ptype, rmod, idx);
			continue;
		  }

		    /* A SystemVerilog vector input for a single instance
		       supplies a minimum expression width. Keep self-determined
		       widths for instance arrays, which use them to choose
		       between broadcasting and splitting. */
		  int context_width = -1;
		  bool widen_context_only = false;
		  const PENumber*literal = dynamic_cast<PENumber*>(pins[idx]);
		  if ((literal && literal->value().is_single()) ||
		      (instance.size() == 1 && dynamic_cast<PEStreamingConcat*>(pins[idx]))) {
			context_width = prts_vector_width;
		  } else if (gn_system_verilog() && instance.size() == 1 && !prts.empty() &&
		             prts[0]->data_type() != IVL_VT_REAL) {
			context_width = prts_vector_width;
			widen_context_only = true;
		  }
		    // FIXME: The default value is getting the wrong value for
		    //        an array instance since only one scope is used
		    //        and the value can be different for each scope.
		    //        Need to rework the code to support this.
		  NetScope* elab_scope = scope;
		  if (using_default) {
//if (instance.size() > 1) {
//      for (unsigned inst = 0 ;  inst < instance.size() ;  inst += 1) {
//	    cerr << get_fileline() << ": FIXME: Instance " << inst
//	         << " has scope: " << elab_scope_inst[inst]->fullname() << endl;
//      }
//}
			if (instance.size() > 1) {
			      cerr << get_fileline() << ": sorry: An input port "
			           << "default value is not currently supported "
			           << "for a module instance array." << endl;
			      des->errors += 1;
			      continue;
			}
			elab_scope = elab_scope_inst[0];
		  }
		  NetExpr*tmp_expr = elab_and_eval(des, elab_scope, pins[idx], context_width, using_default,
						   false, IVL_VT_NO_TYPE, false, true, widen_context_only);
		  if (tmp_expr == 0) {
			cerr << pins[idx]->get_fileline()
			     << ": error: Failed to elaborate input port '"
			     << port_name << "' "
			     << (using_default ? "default value" : "expression")
			     << " (" << *pins[idx] << ") in instance "
			     << scope->fullname() << "." << get_name()
			     << " of module: " << rmod->mod_name() << "." << endl;
			des->errors += 1;
			continue;
		  }

		  if (debug_elaborate) {
			cerr << get_fileline() << ": debug: "
			     << "Elaborating INPUT port expression: " << *tmp_expr << endl;
		  }

		  unsigned synth_errors = des->errors;
		  sig = tmp_expr->synthesize(des, scope, tmp_expr);
		  if (sig == 0) {
			  // The synthesis may have reported the error.
			if (des->errors == synth_errors)
			      cerr << pins[idx]->get_fileline()
				   << ": internal error: Port expression "
				   << "too complicated for elaboration." << endl;
			continue;
		  }

		  delete tmp_expr;
		  if (!sig->get_lineno()) sig->set_line(*this);

		  if (ptype == NetNet::PINPUT && gn_var_can_be_uwire()) {
			for (unsigned int i = 0; i < prts.size(); i++) {
			      if (prts[i]->type() == NetNet::REG)
				    prts[i]->type(NetNet::UNRESOLVED_WIRE);
			}
		  }

		    // Add module input buffers if needed
		  if (need_bufz_for_input_port(prts, sig, rmod) || gn_interconnect_flag) {
			  // FIXME improve this for multiple module instances
			NetScope* inner_scope = scope->instance_arrays[get_name()][0];

			NetBUFZ*tmp = new NetBUFZ(inner_scope, inner_scope->local_symbol(),
			                          sig->vector_width(), true, gn_interconnect_flag ? idx : -1);
			tmp->set_line(*this);
			des->add_node(tmp);
			connect(tmp->pin(1), sig->pin(0));

			const netvector_t*tmp2_vec = new netvector_t(sig->data_type(),
			                                             sig->vector_width()-1,0);
			NetNet*tmp2 = new NetNet(inner_scope, inner_scope->local_symbol(),
			                         NetNet::WIRE, tmp2_vec);
			tmp2->local_flag(true);
			tmp2->set_line(*this);
			connect(tmp->pin(0), tmp2->pin(0));
			sig = tmp2;
		  }

		    // If we have a real signal driving a bit/vector port
		    // then we convert the real value using the appropriate
		    // width cast. Since a real is only one bit the whole
		    // thing needs to go to each instance when arrayed.
		  if ((sig->data_type() == IVL_VT_REAL ) &&
		      !prts.empty() && (prts[0]->data_type() != IVL_VT_REAL )) {
			sig = cast_to_int4(des, scope, sig,
			                   prts_vector_width/instance.size());
		  }
		    // If we have a bit/vector signal driving a real port
		    // then we convert the value to a real.
		  if ((sig->data_type() != IVL_VT_REAL ) &&
		      !prts.empty() && (prts[0]->data_type() == IVL_VT_REAL )) {
			sig = cast_to_real(des, scope, sig);
		  }
		    // If we have a 4-state bit/vector signal driving a
		    // 2-state port then we convert the value to 2-state.
		  if ((sig->data_type() == IVL_VT_LOGIC ) &&
		      !prts.empty() && (prts[0]->data_type() == IVL_VT_BOOL )) {
			sig = cast_to_int2(des, scope, sig,
					   sig->vector_width());
		  }

	    } else if (ptype == NetNet::PREF) {

		    /* Reference ports are not supported yet; the port
		       declaration has already reported this. Skip the
		       connection so the compiler does not assert on an
		       unsupported port type. */
		  continue;

	    } else if (ptype == NetNet::PINOUT) {

		    // For now, do not support unpacked array outputs.
		  ivl_assert(*this, prts[0]->unpacked_dimensions()==0);

		    /* Inout to/from module. This is a more
		       complicated case, where the expression must be
		       an lnet, but also an r-value net.

		       Normally, this winds up being the same as if we
		       just elaborated as an lnet, as passing a simple
		       identifier elaborates to the same NetNet in
		       both cases so the extra elaboration has no
		       effect. But if the expression passed to the
		       inout port is a part select, a special part
		       select must be created that can pass data in
		       both directions.

		       Use the elaborate_bi_net method to handle all
		       the possible cases. */

		    // A module inout port cannot drive a variable.
		  sig = pins[idx]->elaborate_bi_net(des, scope, false);
		  if (sig == 0) {
			cerr << pins[idx]->get_fileline() << ": error: "
			     << "Inout port expression must support "
			     << "continuous assignment." << endl;
			cerr << pins[idx]->get_fileline() << ":      : Port "
			     << (idx+1) << " (" << port_name << ") of "
			     << rmod->mod_name() << " is connected to "
			     << *pins[idx] << endl;
			des->errors += 1;
			continue;
		  }

		    // We do not support automatic bits to real conversion
		    // for inout ports.
		  if ((sig->data_type() == IVL_VT_REAL ) &&
		      (prts[0]->data_type() != IVL_VT_REAL )) {
			cerr << pins[idx]->get_fileline() << ": error: "
			     << "Cannot automatically connect bit based "
			        "inout port " << (idx+1) << " (" << port_name
			     << ") of module " << rmod->mod_name()
			     << " to real signal " << sig->name() << "." << endl;
			des->errors += 1;
			continue;
		  }

		    // We do not support real inout ports at all.
		  if (prts[0]->data_type() == IVL_VT_REAL ) {
			cerr << pins[idx]->get_fileline() << ": error: "
			     << "No support for connecting real inout ports ("
			        "port " << (idx+1) << " (" << port_name
			     << ") of module " << rmod->mod_name() << ")." << endl;
			des->errors += 1;
			continue;
		  }


	    } else {

		    /* Port type must be OUTPUT here. */
		  ivl_assert(*this, ptype == NetNet::POUTPUT);

		    // Special case: If the output port is an unpacked
		    // array, then there should be no sub-ports and
		    // the passed port expression is processed
		    // differently. Note that we are calling it the
		    // "r-value" expression, but since this is an
		    // output port, we assign to it from the internal object.
		  if (prts[0]->unpacked_dimensions() > 0) {
			elaborate_unpacked_port(des, scope, prts[0], pins[idx],
						ptype, rmod, idx);
			continue;
		  }

		    // At this point, arrays are handled.
		  ivl_assert(*this, prts[0]->unpacked_dimensions()==0);

		    /* Output from module. Elaborate the port
		       expression as the l-value of a continuous
		       assignment, as the port will continuous assign
		       into the port. */

		    // A module output port can drive a variable.
		  sig = pins[idx]->elaborate_lnet(des, scope, true);
		  if (sig == 0) {
			cerr << pins[idx]->get_fileline() << ": error: "
			     << "Output port expression must support a "
			     << "continuous assignment." << endl;
			cerr << pins[idx]->get_fileline() << ":      : Port "
			     << (idx+1) << " (" << port_name << ") of "
			     << rmod->mod_name() << " is connected to "
			     << scope_path(scope) << "." << *pins[idx] << endl;
			des->errors += 1;
			continue;
		  }

		    // An enum variable may only be driven by a port of the
		    // same enum type (IEEE 1800-2023 6.19.3, 23.3.3.2).
		  if (const netenum_t*lval_enum = sig->enumeration()) {
			const netenum_t*rval_enum =
			      (mport.size() == 1 && !prts.empty())
			      ? prts[0]->enumeration() : nullptr;
			if (!rval_enum) {
			      cerr << pins[idx]->get_fileline() << ": error: "
				   << "This assignment requires an explicit cast."
				   << endl;
			      des->errors += 1;
			      continue;
			} else if (!lval_enum->matches(rval_enum)) {
			      cerr << pins[idx]->get_fileline() << ": error: "
				   << "Enumeration type mismatch in assignment."
				   << endl;
			      des->errors += 1;
			      continue;
			}
		  }

		    // If we have a real port driving a bit/vector signal
		    // then we convert the real value using the appropriate
		    // width cast. Since a real is only one bit the whole
		    // thing needs to go to each instance when arrayed.
		  if ((sig->data_type() != IVL_VT_REAL ) &&
		      (prts[0]->data_type() == IVL_VT_REAL )) {
			if (sig->vector_width() % instance.size() != 0) {
			      cerr << pins[idx]->get_fileline() << ": error: "
			              "When automatically converting a real "
			              "port of an arrayed instance to a bit "
			              "signal" << endl;
			      cerr << pins[idx]->get_fileline() << ":      : "
			              "the signal width ("
			           << sig->vector_width() << ") must be an "
			              "integer multiple of the instance count ("
			           << instance.size() << ")." << endl;
			      des->errors += 1;
			      continue;
			}
			prts_vector_width = sig->vector_width();
			for (unsigned pidx = 0; pidx < prts.size(); pidx += 1) {
			      prts[pidx] = cast_to_int4(des, scope, prts[pidx],
			                               prts_vector_width /
			                               instance.size());
			}
		  }

		    // If we have a bit/vector port driving a single real
		    // signal then we convert the value to a real.
		  if ((sig->data_type() == IVL_VT_REAL ) &&
		      (prts[0]->data_type() != IVL_VT_REAL )) {
			prts_vector_width -= prts[0]->vector_width() - 1;
			prts[0] = cast_to_real(des, scope, prts[0]);
			  // No support for multiple real drivers.
			if (instance.size() != 1) {
			      cerr << pins[idx]->get_fileline() << ": error: "
			           << "Cannot connect an arrayed instance of "
			              "module " << rmod->mod_name() << " to "
			              "real signal " << sig->name() << "."
			           << endl;
			      des->errors += 1;
			      continue;
			}
		  }

		    // If we have a 4-state bit/vector port driving a
		    // 2-state signal then we convert the value to 2-state.
		  if ((sig->data_type() == IVL_VT_BOOL ) &&
		      (prts[0]->data_type() == IVL_VT_LOGIC )) {
			for (unsigned pidx = 0; pidx < prts.size(); pidx += 1) {
			      prts[pidx] = cast_to_int2(des, scope, prts[pidx],
			                                prts[pidx]->vector_width());
			}
		  }

		    // A real to real connection is not allowed for arrayed
		    // instances. You cannot have multiple real drivers.
		  if ((sig->data_type() == IVL_VT_REAL ) &&
		      (prts[0]->data_type() == IVL_VT_REAL ) &&
		      instance.size() != 1) {
			cerr << pins[idx]->get_fileline() << ": error: "
			     << "An arrayed instance of " << rmod->mod_name()
			     << " cannot have a real port (port " << (idx+1)
			     << " : " << port_name << ") connected to a "
			        "real signal (" << sig->name() << ")." << endl;
			des->errors += 1;
			continue;
		  }

	    }

	    ivl_assert(*this, sig);

#ifndef NDEBUG
	    if ((! prts.empty())
		&& (ptype != NetNet::PINPUT)) {
		  ivl_assert(*this, sig->type() != NetNet::REG);
	    }
#endif

	      /* If we are working with an instance array, then the
		 signal width must match the port width exactly. */
	    if ((instance.size() != 1)
		&& (sig->vector_width() != prts_vector_width)
		&& (sig->vector_width() != prts_vector_width/instance.size())) {
		  cerr << pins[idx]->get_fileline() << ": error: "
		       << "Port expression width " << sig->vector_width()
		       << " does not match expected width "<< prts_vector_width
		       << " or " << (prts_vector_width/instance.size())
		       << "." << endl;
		  des->errors += 1;
		  continue;
	    }

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": debug: " << get_name()
		       << ": Port " << (idx+1) << " (" << port_name
		       << ") has vector width of " << prts_vector_width
		       << "." << endl;
	    }

	      // Check that the parts have matching pin counts. If
	      // not, they are different widths. Note that idx is 0
	      // based, but users count parameter positions from 1.
	    if ((instance.size() == 1)
		&& (prts_vector_width != sig->vector_width())) {
		  bool as_signed = false;

		  switch (ptype) {
		    case NetNet::POUTPUT:
			as_signed = prts[0]->get_signed();
			break;
		    case NetNet::PINPUT:
			as_signed = sig->get_signed();
			break;
		    case NetNet::PINOUT:
			  /* This may not be correct! */
			as_signed = prts[0]->get_signed() && sig->get_signed();
			break;
		    case NetNet::PREF:
			ivl_assert(*this, 0);
			break;
		    default:
			ivl_assert(*this, 0);
		  }

		  cerr << get_fileline() << ": warning: Port " << (idx+1)
		       << " (" << port_name << ") of module "
		       << type_ << " expects " << prts_vector_width <<
			" bit(s), given " << sig->vector_width() << "." << endl;

		    // Delete this when inout ports pad correctly.
		  if (ptype == NetNet::PINOUT) {
		     if (prts_vector_width > sig->vector_width()) {
			cerr << get_fileline() << ":        : Leaving "
			     << (prts_vector_width-sig->vector_width())
			     << " high bits of the port unconnected."
			     << endl;
		     } else {
			cerr << get_fileline() << ":        : Leaving "
			     << (sig->vector_width()-prts_vector_width)
			     << " high bits of the expression dangling."
			     << endl;
		     }
		    // Keep the if, but delete the "} else" when fixed.
		  } else if (prts_vector_width > sig->vector_width()) {
			cerr << get_fileline() << ":        : Padding ";
			if (as_signed) cerr << "(signed) ";
			cerr << (prts_vector_width-sig->vector_width())
			     << " high bits of the port."
			     << endl;
		  } else {
			if (ptype == NetNet::PINPUT) {
			      cerr << get_fileline() << ":        : Pruning ";
			} else {
			      cerr << get_fileline() << ":        : Padding ";
			}
			if (as_signed) cerr << "(signed) ";
			cerr << (sig->vector_width()-prts_vector_width)
			     << " high bits of the expression."
			     << endl;
		  }

		  sig = resize_net_to_port_(des, scope, sig, prts_vector_width,
					    ptype, as_signed);
	    }

	      // Connect the sig expression that is the context of the
	      // module instance to the ports of the elaborated module.

	      // The prts_pin_count variable is the total width of the
	      // port and is the maximum number of connections to
	      // make. sig is the elaborated expression that connects
	      // to that port. If sig has too few pins, then reduce
	      // the number of connections to make.

	      // Connect this many of the port pins. If the expression
	      // is too small, then reduce the number of connects.
	    unsigned ccount = prts_vector_width;
	    if (instance.size() == 1 && sig->vector_width() < ccount)
		  ccount = sig->vector_width();

	      // Now scan the concatenation that makes up the port,
	      // connecting pins until we run out of port pins or sig
	      // pins. The sig object is the NetNet that is connected
	      // to the port from the outside, and the prts object is
	      // an array of signals to be connected to the sig.


	    if (prts.size() == 1) {

		    // The simplest case, there are no
		    // parts/concatenations on the inside of the
		    // module, so the port and sig need simply be
		    // connected directly. But don't collapse ports
		    // that are a delay path destination, to avoid
		    // the delay being applied to other drivers of
		    // the external signal.
		  if (prts[0]->delay_paths() > 0 || (gn_interconnect_flag == true && ptype == NetNet::POUTPUT)) {
			  // FIXME improve this for multiple module instances
			NetScope* inner_scope = scope->instance_arrays[get_name()][0];

			isolate_and_connect(des, inner_scope, this, prts[0], sig, ptype, gn_interconnect_flag ? idx : -1);
		  } else {
			connect(prts[0]->pin(0), sig->pin(0));
		  }

	    } else if (sig->vector_width()==prts_vector_width/instance.size()
		       && prts.size()/instance.size() == 1) {

		  if (debug_elaborate){
			cerr << get_fileline() << ": debug: " << get_name()
			     << ": Replicating " << prts_vector_width
			     << " bits across all "
			     << prts_vector_width/instance.size()
			     << " sub-ports." << endl;
		  }

		    // The signal width is exactly the width of a
		    // single instance of the port. In this case,
		    // connect the sig to all the ports identically.
		  for (unsigned ldx = 0 ;  ldx < prts.size() ;	ldx += 1) {
			if (prts[ldx]->delay_paths() > 0) {
			      isolate_and_connect(des, scope, this, prts[ldx], sig, ptype);
			} else {
			      connect(prts[ldx]->pin(0), sig->pin(0));
			}
		  }

	    } else switch (ptype) {
		case NetNet::POUTPUT:
		  NetConcat*ctmp;
		  ctmp = new NetConcat(scope, scope->local_symbol(),
				       prts_vector_width, prts.size());
		  ctmp->set_line(*this);
		  des->add_node(ctmp);
		  connect(ctmp->pin(0), sig->pin(0));
		  for (unsigned ldx = 0 ;  ldx < prts.size() ;  ldx += 1) {
			connect(ctmp->pin(ldx+1),
				prts[prts.size()-ldx-1]->pin(0));
		  }
		  break;

		case NetNet::PINPUT:
		  if (debug_elaborate){
			cerr << get_fileline() << ": debug: " << get_name()
			     << ": Dividing " << prts_vector_width
			     << " bits across all "
			     << prts_vector_width/instance.size()
			     << " input sub-ports of port "
			     << (idx+1) << "." << endl;
		  }

		  for (unsigned ldx = 0, spin = 0 ;
		       ldx < prts.size() ;  ldx += 1) {
			NetNet*sp = prts[prts.size()-ldx-1];
			NetPartSelect*ptmp = new NetPartSelect(sig, spin,
							   sp->vector_width(),
							   NetPartSelect::VP);
			ptmp->set_line(*this);
			des->add_node(ptmp);
			connect(ptmp->pin(0), sp->pin(0));
			spin += sp->vector_width();
		  }
		  break;

		case NetNet::PINOUT:
		  for (unsigned ldx = 0, spin = 0 ;
		       ldx < prts.size() ;  ldx += 1) {
			NetNet*sp = prts[prts.size()-ldx-1];
			NetTran*ttmp = new NetTran(scope,
			                           scope->local_symbol(),
			                           sig->vector_width(),
			                           sp->vector_width(),
			                           spin);
			ttmp->set_line(*this);
			des->add_node(ttmp);
			connect(ttmp->pin(0), sig->pin(0));
			connect(ttmp->pin(1), sp->pin(0));
			spin += sp->vector_width();
		  }
		  break;

		case NetNet::PREF:
		  cerr << get_fileline() << ": sorry: "
		       << "Reference ports not supported yet." << endl;
		  des->errors += 1;
		  break;

		case NetNet::PIMPLICIT:
		  cerr << get_fileline() << ": internal error: "
		       << "Unexpected IMPLICIT port" << endl;
		  des->errors += 1;
		  break;
		case NetNet::NOT_A_PORT:
		  cerr << get_fileline() << ": internal error: "
		       << "Unexpected NOT_A_PORT port." << endl;
		  des->errors += 1;
		  break;
	    }

      }

}

/*
 * From a UDP definition in the source, make a NetUDP
 * object. Elaborate the pin expressions as netlists, then connect
 * those networks to the pins.
 */

void PGModule::elaborate_udp_(Design*des, PUdp*udp, NetScope*scope) const
{
      delay_exprs_t delays;

      perm_string my_name = get_name();
      if (my_name == 0)
	    my_name = scope->local_symbol();

	/* When the parser notices delay expressions in front of a
	   module or primitive, it interprets them as parameter
	   overrides. Correct that misconception here. */
      if (overrides_) {
	    if (overrides_->size() > 2) {
		  cerr << get_fileline() << ": error: UDPs take at most two "
		          "delay arguments." << endl;
		  des->errors += 1;
	    } else {
		  PDelays tmp_del;
		  tmp_del.set_delays(overrides_, false);
		  tmp_del.eval_delays(des, scope, delays, true);
	    }
      }

      long low = 0, high = 0;
      unsigned inst_count = calculate_array_size_(des, scope, high, low);
      if (inst_count == 0) return;

      if (inst_count != 1) {
	    cerr << get_fileline() << ": sorry: UDPs with a range ("
	         << my_name << " [" << high << ":" << low << "]) are "
	         << "not supported." << endl;
	    des->errors += 1;
	    return;
      }

      ivl_assert(*this, udp);
      NetUDP*net = new NetUDP(scope, my_name, udp->ports.size(), udp);
      net->set_line(*this);
      net->delay_times(delays);

      struct attrib_list_t*attrib_list;
      unsigned attrib_list_n = 0;
      attrib_list = evaluate_attributes(attributes, attrib_list_n,
					des, scope);

      for (unsigned adx = 0 ;  adx < attrib_list_n ;  adx += 1)
	    net->attribute(attrib_list[adx].key, attrib_list[adx].val);

      delete[]attrib_list;


	// This is the array of pin expressions, shuffled to match the
	// order of the declaration. If the source instantiation uses
	// bind by order, this is the same as the source
	// list. Otherwise, the source list is rearranged by name
	// binding into this list.
      vector<PExpr*>pins;

	// Detect binding by name. If I am binding by name, then make
	// up a pins array that reflects the positions of the named
	// ports. If this is simply positional binding in the first
	// place, then get the binding from the base class.
      if (pins_) {
	    unsigned nexp = udp->ports.size();
	    pins = vector<PExpr*>(nexp);

	      // Scan the bindings, matching them with port names.
	    for (unsigned idx = 0 ;  idx < npins_ ;  idx += 1) {

		    // Given a binding, look at the module port names
		    // for the position that matches the binding name.
		  unsigned pidx = udp->find_port(pins_[idx].name);

		    // If the port name doesn't exist, the find_port
		    // method will return the port count. Detect that
		    // as an error.
		  if (pidx == nexp) {
			cerr << get_fileline() << ": error: port ``" <<
			      pins_[idx].name << "'' is not a port of "
			     << get_name() << "." << endl;
			des->errors += 1;
			continue;
		  }

		    // If I already bound something to this port, then
		    // the (*exp) array will already have a pointer
		    // value where I want to place this expression.
		  if (pins[pidx]) {
			cerr << get_fileline() << ": error: port ``" <<
			      pins_[idx].name << "'' already bound." <<
			      endl;
			des->errors += 1;
			continue;
		  }

		    // OK, do the binding by placing the expression in
		    // the right place.
		  pins[pidx] = pins_[idx].parm;
	    }

      } else {

	      /* Otherwise, this is a positional list of port
		 connections. In this case, the port count must be
		 right. Check that is is, the get the pin list. */

	    if (pin_count() != udp->ports.size()) {
		  cerr << get_fileline() << ": error: Wrong number "
			"of ports. Expecting " << udp->ports.size() <<
			", got " << pin_count() << "."
		       << endl;
		  des->errors += 1;
		  return;
	    }

	      // No named bindings, just use the positional list I
	      // already have.
	    ivl_assert(*this, pin_count() == udp->ports.size());
	    pins = get_pins();
      }


	/* Handle the output port of the primitive special. It is an
	   output port (the only output port) so must be passed an
	   l-value net. */
      if (pins[0] == 0) {
	    cerr << get_fileline() << ": warning: output port unconnected."
		 << endl;

      } else {
	      // A UDP can drive a variable.
	    NetNet*sig = pins[0]->elaborate_lnet(des, scope, true);
	    if (sig == 0) {
		  cerr << get_fileline() << ": error: "
		       << "Output port expression is not valid." << endl;
		  cerr << get_fileline() << ":      : Output "
		       << "port of " << udp->name_
		       << " is " << udp->ports[0] << "." << endl;
		  des->errors += 1;
		  return;
	    } else {
		  connect(sig->pin(0), net->pin(0));
	    }
	    if (sig->vector_width() != 1) {
		  cerr << get_fileline() << ": error: "
		       << "Output port expression " << *pins[0]
		       << " is too wide (" << sig->vector_width()
		       << ") expected 1." << endl;
		  des->errors += 1;
	    }
      }

	/* Run through the pins, making netlists for the pin
	   expressions and connecting them to the pin in question. All
	   of this is independent of the nature of the UDP. */
      for (unsigned idx = 1 ;  idx < net->pin_count() ;  idx += 1) {
	    if (pins[idx] == 0)
		  continue;

	    NetExpr*expr_tmp = elab_and_eval(des, scope, pins[idx], 1);
	    if (expr_tmp == 0) {
		  cerr << "internal error: Expression too complicated "
			"for elaboration:" << *pins[idx] << endl;
		  continue;
	    }
	    NetNet*sig = expr_tmp->synthesize(des, scope, expr_tmp);
	    ivl_assert(*this, sig);
	    sig->set_line(*this);

	    delete expr_tmp;

	    connect(sig->pin(0), net->pin(idx));
	    if (sig->vector_width() != 1) {
		  cerr << get_fileline() << ": error: "
		       << "Input port expression " << *pins[idx]
		       << " is too wide (" << sig->vector_width()
		       << ") expected 1." << endl;
		  des->errors += 1;
	    }
      }

	// All done. Add the object to the design.
      des->add_node(net);
}


bool PGModule::elaborate_sig(Design*des, NetScope*scope) const
{
      if (bound_type_) {
	    return elaborate_sig_mod_(des, scope, bound_type_);
      }

	// Look for the module type
      map<perm_string,Module*>::const_iterator mod = pform_modules.find(type_);
      if (mod != pform_modules.end())
	    return elaborate_sig_mod_(des, scope, (*mod).second);

	// elaborate_sig_udp_ currently always returns true so skip all this
	// for now.
#if 0
      map<perm_string,PUdp*>::const_iterator udp = pform_primitives.find(type_);
      if (udp != pform_primitives.end())
	    return elaborate_sig_udp_(des, scope, (*udp).second);
#endif

      return true;
}


void PGModule::elaborate(Design*des, NetScope*scope) const
{
      if (bound_type_) {
	    elaborate_mod_(des, bound_type_, scope);
	    return;
      }

	// Look for the module type
      map<perm_string,Module*>::const_iterator mod = pform_modules.find(type_);
      if (mod != pform_modules.end()) {
	    elaborate_mod_(des, (*mod).second, scope);
	    return;
      }

	// Try a primitive type
      map<perm_string,PUdp*>::const_iterator udp = pform_primitives.find(type_);
      if (udp != pform_primitives.end()) {
	    ivl_assert(*this, (*udp).second);
	    elaborate_udp_(des, (*udp).second, scope);
	    return;
      }

      if (!ignore_missing_modules) {
        cerr << get_fileline() << ": internal error: Unknown module type: " <<
	      type_ << endl;
      }
}

void PGModule::elaborate_scope(Design*des, NetScope*sc) const
{
	// If the module type is known by design, then go right to it.
      if (bound_type_) {
	    elaborate_scope_mod_(des, bound_type_, sc);
	    return;
      }

	// Look for the module type
      map<perm_string,Module*>::const_iterator mod = pform_modules.find(type_);
      if (mod != pform_modules.end()) {
	    elaborate_scope_mod_(des, mod->second, sc);
	    return;
      }

	// Try a primitive type
      map<perm_string,PUdp*>::const_iterator udp = pform_primitives.find(type_);
      if (udp != pform_primitives.end())
	    return;

	// Not a module or primitive that I know about yet, so try to
	// load a library module file (which parses some new Verilog
	// code) and try again.
      int parser_errors = 0;
      if (load_module(type_, parser_errors)) {

	      // Try again to find the module type
	    mod = pform_modules.find(type_);
	    if (mod != pform_modules.end()) {
		  elaborate_scope_mod_(des, mod->second, sc);
		  return;
	    }

	      // Try again to find a primitive type
	    udp = pform_primitives.find(type_);
	    if (udp != pform_primitives.end())
		  return;
      }

      if (parser_errors) {
            cerr << get_fileline() << ": error: Failed to parse library file." << endl;
            des->errors += parser_errors + 1;
      }

	// Not a module or primitive that I know about or can find by
	// any means, so give up.
      if (!ignore_missing_modules) {
        cerr << get_fileline() << ": error: Unknown module type: " << type_ << endl;
        missing_modules[type_] += 1;
        des->errors += 1;
      }
}


NetProc* Statement::elaborate(Design*des, NetScope*) const
{
      cerr << get_fileline() << ": internal error: elaborate: "
	    "What kind of statement? " << typeid(*this).name() << endl;
      NetProc*cur = new NetProc;
      des->errors += 1;
      return cur;
}


NetAssign_* PAssign_::elaborate_lval(Design*des, NetScope*scope) const
{
	// A function called as a task does not have an L-value.
      if (! lval_) {
	      // The R-value must be a simple function call.
	    assert (dynamic_cast<PECallFunction*>(rval_));
	    PExpr::width_mode_t mode = PExpr::SIZED;
	    rval_->test_width(des, scope, mode);
	      // Create a L-value that matches the function return type.
	    NetNet*tmp;
	    const netvector_t*tmp_vec = new netvector_t(rval_->expr_type(),
	                                                rval_->expr_width()-1, 0,
	                                                rval_->has_sign());

	    if(rval_->expr_type() == IVL_VT_DARRAY) {
		const netdarray_t*darray = new netdarray_t(tmp_vec);
		tmp = new NetNet(scope, scope->local_symbol(), NetNet::REG, darray);
	    } else {
		tmp = new NetNet(scope, scope->local_symbol(), NetNet::REG, tmp_vec);
	    }

	    tmp->set_line(*rval_);
	    NetAssign_*lv = new NetAssign_(tmp);
	    return lv;
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PAssign_::elaborate_lval: "
		 << "lval_ = " << *lval_ << endl;
	    cerr << get_fileline() << ": PAssign_::elaborate_lval: "
		 << "lval_ expr type = " << typeid(*lval_).name() << endl;
      }

      return lval_->elaborate_lval(des, scope, false, false, is_init_);
}

static NetExpr*elaborate_delay_expr(PExpr*expr, Design*des, NetScope*scope);

/*
 * Test if the l-value is a member of an interface that is accessed
 * through a virtual interface, and if it is, elaborate the assignment.
 * The instance is selected by the handle at run time, so the code
 * generator gets this as a call of an internal task with the handle,
 * the member name, the value, the offset of the part of the member that
 * is written, and the delay, if any. A compound assignment writes the
 * result of the operation on the member. The proc is nil if there are
 * errors.
 */
bool PAssign_::elaborate_vif_(Design*des, NetScope*scope, bool nb, char op,
			      NetProc*&proc) const
{
      proc = nullptr;

      const PEIdent*ident = dynamic_cast<const PEIdent*>(lval_);
      NetExpr*handle;
      NetNet*member;
      if (!ident || !ident->elaborate_vif_member(des, scope, handle, member))
	    return false;
      if (!handle)
	    return true;

      if (member->type() != NetNet::REG) {
	    cerr << get_fileline() << ": error: " << member->name()
		 << " is not a variable, so it cannot be assigned through"
		 << " a virtual interface." << endl;
	    des->errors += 1;
	    delete handle;
	    return true;
      }

      if (event_ || count_) {
	    cerr << get_fileline() << ": sorry: Event controls in"
		 << " assignments through a virtual interface are not"
		 << " supported." << endl;
	    des->errors += 1;
	    delete handle;
	    return true;
      }

      if (nb && member->data_type() == IVL_VT_STRING) {
	    cerr << get_fileline() << ": sorry: Nonblocking assignments to"
		 << " string members through a virtual interface are not"
		 << " supported." << endl;
	    des->errors += 1;
	    delete handle;
	    return true;
      }

      NetExpr*offset = nullptr;
      unsigned wid = member->vector_width();
      if (!ident->elaborate_vif_lval_select(des, scope, member, offset, wid)) {
	    delete handle;
	    return true;
      }
      ivl_type_t rv_type = offset ? nullptr : member->net_type();
	// A real or string member has no offset. The code generator
	// uses that to tell a string literal from a vector value.
      if (!offset && type_is_vectorable(member->data_type()))
	    offset = new NetEConst(verinum((uint64_t)0, 32));
      else if (!offset)
	    offset = new NetENull;

      NetExpr*rv;
      if (op) {
	    PExpr*tmp;
	    if (op == 'l' || op == 'r' || op == 'R')
		  tmp = new PEBShift(op, lval_, rval_);
	    else
		  tmp = new PEBinary(op, lval_, rval_);
	    tmp->set_line(*this);
	    rv = elaborate_rval_expr(des, scope, rv_type, member->data_type(),
				     wid, tmp, is_constant_);
	    delete tmp;
      } else {
	    rv = elaborate_rval_(des, scope, rv_type, member->data_type(), wid);
      }

      NetExpr*delay = nullptr;
      if (rv && delay_) {
	    delay = elaborate_delay_expr(delay_, des, scope);
	    if (!delay) {
		  delete rv;
		  rv = nullptr;
	    }
      }
      if (!rv) {
	    delete handle;
	    delete offset;
	    return true;
      }
      if (nb && !delay)
	    delay = new NetEConst(verinum((uint64_t)0, 64));

      vector<NetExpr*> argv = { handle,
	    new NetEConst(verinum(member->name().str())), rv, offset };
      if (delay)
	    argv.push_back(delay);
      NetSTask*sys = new NetSTask(nb ? "$ivl_vif$assign" : "$ivl_vif$store",
				  IVL_SFUNC_AS_TASK_IGNORE, argv);
      sys->set_line(*this);
      proc = sys;
      return true;
}

NetExpr* PAssign_::elaborate_rval_(Design*des, NetScope*scope,
				   ivl_type_t net_type) const
{
      ivl_assert(*this, rval_);

      NetExpr*rv = elaborate_rval_expr(des, scope, net_type, rval_,
				       is_constant_);

      if (!is_constant_ || !rv) return rv;

      cerr << get_fileline() << ": error: "
            "The RHS expression must be constant." << endl;
      cerr << get_fileline() << "       : "
            "This expression violates the rule: " << *rv << endl;
      des->errors += 1;
      delete rv;
      return 0;
}

NetExpr* PAssign_::elaborate_rval_(Design*des, NetScope*scope,
				   ivl_type_t lv_net_type,
				   ivl_variable_type_t lv_type,
				   unsigned lv_width,
				   bool force_unsigned) const
{
      ivl_assert(*this, rval_);

      NetExpr*rv = elaborate_rval_expr(des, scope, lv_net_type, lv_type, lv_width,
				       rval(), is_constant_, force_unsigned);

      if (!is_constant_ || !rv) return rv;

      if (dynamic_cast<NetEConst*>(rv)) return rv;
      if (dynamic_cast<NetECReal*>(rv)) return rv;

      cerr << get_fileline() << ": error: "
            "The RHS expression must be constant." << endl;
      cerr << get_fileline() << "       : "
            "This expression violates the rule: " << *rv << endl;
      des->errors += 1;
      delete rv;
      return 0;
}

/*
 * This function elaborates delay expressions. This is a little
 * different from normal elaboration because the result may need to be
 * scaled.
 */
static NetExpr*elaborate_delay_expr(PExpr*expr, Design*des, NetScope*scope)
{
      NetExpr*dex = elab_and_eval(des, scope, expr, -1);

	// If the elab_and_eval returns nil, then the function
	// failed. It should already have printed an error message,
	// but we can add some detail. Lets add the error count, just
	// in case.
      if (dex == 0) {
	    cerr << expr->get_fileline() << ": error: "
		 << "Unable to elaborate (or evaluate) delay expression."
		 << endl;
	    des->errors += 1;
	    return 0;
      }

      check_for_inconsistent_delays(scope);

	/* If the delay expression is a real constant or vector
	   constant, then evaluate it, scale it to the local time
	   units, and return an adjusted NetEConst. */

      if (NetECReal*tmp = dynamic_cast<NetECReal*>(dex)) {
	    uint64_t delay = get_scaled_time_from_real(des, scope, tmp);

	    delete tmp;
	    NetEConst*tmp2 = new NetEConst(verinum(delay, 64));
	    tmp2->set_line(*expr);
	    return tmp2;
      }


      if (NetEConst*tmp = dynamic_cast<NetEConst*>(dex)) {
	    verinum fn = tmp->value();
	    uint64_t delay = des->scale_to_precision(fn.as_ulong64(), scope);

	    delete tmp;
	    NetEConst*tmp2 = new NetEConst(verinum(delay, 64));
	    tmp2->set_line(*expr);
	    return tmp2;
      }


	/* The expression is not constant, so generate an expanded
	   expression that includes the necessary scale shifts, and
	   return that expression. */
      ivl_assert(*expr, dex);
      if (dex->expr_type() == IVL_VT_REAL) {
	      // Scale the real value.
	    int shift = scope->time_unit() - scope->time_precision();
	    ivl_assert(*expr, shift >= 0);
	    double round = 1;
	    for (int lp = 0; lp < shift; lp += 1) round *= 10.0;

	    NetExpr*scal_val = new NetECReal(verireal(round));
	    scal_val->set_line(*expr);
	    dex = new NetEBMult('*', dex, scal_val, 1, true);
	    dex->set_line(*expr);

	      // Cast this part of the expression to an integer.
	    dex = new NetECast('v', dex, 64, false);
	    dex->set_line(*expr);

	      // Now scale the integer value.
	    shift = scope->time_precision() - des->get_precision();
	    ivl_assert(*expr, shift >= 0);
	    uint64_t scale = 1;
	    for (int lp = 0; lp < shift; lp += 1) scale *= 10;

	    scal_val = new NetEConst(verinum(scale, 64));
	    scal_val->set_line(*expr);
	    dex = new NetEBMult('*', dex, scal_val, 64, false);
	    dex->set_line(*expr);
      } else {
	    int shift = scope->time_unit() - des->get_precision();
	    ivl_assert(*expr, shift >= 0);
	    uint64_t scale = 1;
	    for (int lp = 0; lp < shift; lp += 1) scale *= 10;

	    NetExpr*scal_val = new NetEConst(verinum(scale, 64));
	    scal_val->set_line(*expr);
	    dex = new NetEBMult('*', dex, scal_val, 64, false);
	    dex->set_line(*expr);
      }

      return dex;
}

/*
 * Is this l-value an element of a queue or dynamic array property of a
 * class object?
 */
static bool is_darray_prop_element_(const NetAssign_*lv)
{
      if (!lv->word() || lv->get_property_idx() < 0)
	    return false;
      ivl_type_t ctype = lv->nest() ? lv->nest()->net_type()
				    : lv->sig()->net_type();
      const netclass_t*cls = dynamic_cast<const netclass_t*>(ctype);
      return cls && dynamic_cast<const netdarray_t*>(
			  cls->get_prop_type(lv->get_property_idx()));
}

NetProc* PAssign::elaborate_compressed_(Design*des, NetScope*scope) const
{
      ivl_assert(*this, ! delay_);
      ivl_assert(*this, ! count_);
      ivl_assert(*this, ! event_);

      NetAssign_*lv = elaborate_lval(des, scope);
      if (!lv) return nullptr;

      const auto lval_info = get_lval_info(lv);

	// Unsigned arithmetic right shifts use the logical shift opcode.
      char op = op_;
      if (op == 'R' && !lv->get_signed()) op = 'r';
      unique_ptr<NetAssign>cur(new NetAssign(lv, op, nullptr));
      cur->set_line(*this);

      bool is_shift = op_ == 'l' || op_ == 'r' || op_ == 'R';
      auto expr = rval();
      PExpr::width_mode_t mode = PExpr::SIZED;
      expr->test_width(des, scope, mode);

      ivl_variable_type_t rtype = expr->expr_type();
      bool is_real = lval_info.type == IVL_VT_REAL || rtype == IVL_VT_REAL;

	// Integral operands share a width and signedness. Shift counts and
	// integral operands paired with a real operand are self-determined.
      unsigned width = expr->expr_width();
      if (!is_shift && !is_real) {
	    width = max(width, lval_info.width);
	    expr->cast_signed(lv->get_signed() && expr->has_sign());
      }
      NetExpr::Ptr rv(expr->elaborate_expr(des, scope, width, PExpr::NO_FLAGS));
      if (!rv) return nullptr;
      eval_expr(rv, width);

      cur->set_rval(rv.release());
      return cur.release();
}

/*
 * Assignments within program blocks are supposed to be run
 * in the Reactive region, but that is currently not supported
 * so find out if we are assigning to something outside a
 * program block and print a warning for that.
 */
static bool lval_not_program_variable(const NetAssign_*lv)
{
      while (lv) {
	    const NetScope*sig_scope = lv->scope();
	    if (! sig_scope->program_block()) return true;
	    lv = lv->more;
      }
      return false;
}

/*
 * Delete each component of an l-value concatenation and its nested
 * l-values. A component must be detached before it is deleted.
 */
static void delete_lval_list_(NetAssign_*lval)
{
      while (lval) {
	    NetAssign_*next = lval->more;
	    lval->more = nullptr;
	    const NetAssign_*cur = lval;
	    while (cur) {
		  const NetAssign_*nest = cur->nest();
		  delete cur;
		  cur = nest;
	    }
	    lval = next;
      }
}

NetProc* PAssign::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      NetProc*vif_proc;
      if (elaborate_vif_(des, scope, false, op_, vif_proc))
	    return vif_proc;

	/* If this is a compressed assignment, then handle the
	   elaboration in a specialized function. */
      if (op_ != 0)
	    return elaborate_compressed_(des, scope);

	/* elaborate the lval. This detects any part selects and mux
	   expressions that might exist. */
      NetAssign_*lv = elaborate_lval(des, scope);
      if (lv == 0) return 0;
      const auto lval_info = get_lval_info(lv);

      if (scope->program_block() && lval_not_program_variable(lv)) {
	    cerr << get_fileline() << ": warning: Program blocking "
	            "assignments are not currently scheduled in the "
	            "Reactive region."
	         << endl;
      }

	/* If there is an internal delay expression, elaborate it. */
      NetExpr*delay = 0;
      if (delay_ != 0)
	    delay = elaborate_delay_expr(delay_, des, scope);

      NetExpr*rv;
      const ivl_type_s*lv_net_type = lv->net_type();

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PAssign::elaborate: ";
	    if (lv_net_type)
		  cerr << "lv_net_type=" << *lv_net_type << endl;
	    else
		  cerr << "lv_net_type=<nil>" << endl;
      }

	/* If the l-value is a compound type of some sort, then use
	   the newer net_type form of the elaborate_rval_ method to
	   handle the new types. */
      if (dynamic_cast<const netclass_t*> (lv_net_type)) {
	    ivl_assert(*this, lv->more==0);
	    rv = elaborate_rval_(des, scope, lv_net_type);

      } else if (const netdarray_t*dtype = dynamic_cast<const netdarray_t*> (lv_net_type)) {
	    ivl_assert(*this, lv->more==0);
	    if (debug_elaborate) {
		  if (lv->word())
			cerr << get_fileline() << ": PAssign::elaborate: "
			     << "lv->word() = " << *lv->word() << endl;
		  else
			cerr << get_fileline() << ": PAssign::elaborate: "
			     << "lv->word() = <nil>" << endl;
	    }
	    ivl_type_t use_lv_type = lv_net_type;
	    if (lv->word())
		  use_lv_type = dtype->element_type();

	    rv = elaborate_rval_(des, scope, use_lv_type);

      } else if (const netuarray_t*utype = dynamic_cast<const netuarray_t*>(lv_net_type)) {
	    ivl_assert(*this, lv->more==0);
	    if (debug_elaborate) {
		  if (lv->word())
			cerr << get_fileline() << ": PAssign::elaborate: "
			     << "lv->word() = " << *lv->word() << endl;
		  else
			cerr << get_fileline() << ": PAssign::elaborate: "
			     << "lv->word() = <nil>" << endl;
	    }
	    ivl_type_t use_lv_type = lv_net_type;
	    if (lv->word())
		  use_lv_type = utype->element_type();

	    ivl_assert(*this, use_lv_type);
	    rv = elaborate_rval_(des, scope, use_lv_type);

      } else {
	      /* Elaborate the r-value expression, then try to evaluate it. */
	    rv = elaborate_rval_(des, scope, lv_net_type, lval_info.type,
				 lval_info.width);
      }

      if (rv == 0) {
	    delete_lval_list_(lv);
	    return 0;
      }
      ivl_assert(*this, rv);

      if (count_) ivl_assert(*this, event_);

	/* Rewrite delayed assignments as assignments that are
	   delayed. For example, a = #<d> b; becomes:

	     begin
	        tmp = b;
		#<d> a = tmp;
	     end

	   If the delay is an event delay, then the transform is
	   similar, with the event delay replacing the time delay. It
	   is an event delay if the event_ member has a value.

	   This rewriting of the expression allows me to not bother to
	   actually and literally represent the delayed assign in the
	   netlist. The compound statement is exactly equivalent. */

      if (delay || event_) {
	    unsigned wid = rv->expr_width();

	    const netvector_t*tmp2_vec = new netvector_t(rv->expr_type(),wid-1,0);
	    NetNet*tmp = new NetNet(scope, scope->local_symbol(),
				    NetNet::REG, tmp2_vec);
	    tmp->local_flag(true);
	    tmp->set_line(*this);

	    NetESignal*sig = new NetESignal(tmp);

	      /* Generate an assignment of the l-value to the temporary... */
	    NetAssign_*lvt = new NetAssign_(tmp);

	    NetAssign*a1 = new NetAssign(lvt, rv);
	    a1->set_line(*this);

	      /* Generate an assignment of the temporary to the r-value... */
	    NetAssign*a2 = new NetAssign(lv, sig);
	    a2->set_line(*this);

	      /* Generate the delay statement with the final
		 assignment attached to it. If this is an event delay,
		 elaborate the PEventStatement. Otherwise, create the
		 right NetPDelay object. For a repeat event control
		 repeat the event and then do the final assignment.  */
	    NetProc*st;
	    if (event_) {
		  if (count_) {
			NetExpr*count = elab_and_eval(des, scope, count_, -1);
			if (count == 0) {
			      cerr << get_fileline() << ": Unable to "
			              "elaborate repeat expression." << endl;
			      des->errors += 1;
			      return 0;
			}
			st = event_->elaborate(des, scope);
			if (st == 0) {
			      cerr << event_->get_fileline() << ": error: "
			              "unable to elaborate event expression."
			      << endl;
			      des->errors += 1;
			      return 0;
			}
			st->set_line(*this);

			  // If the expression is a constant, handle
			  // certain special iteration counts.
			if (const NetEConst*ce = dynamic_cast<NetEConst*>(count)) {
			      long val = ce->value().as_long();
				// We only need the real statement.
			      if (val <= 0) {
				    delete count;
				    delete st;
				    st = 0;

				// We don't need the repeat statement.
			      } else if (val == 1) {
				    delete count;

				// We need a repeat statement.
			      } else {
				    st = new NetRepeat(count, st);
				    st->set_line(*this);
			      }
			} else {
			      st = new NetRepeat(count, st);
			      st->set_line(*this);
			}
		  } else {
			st = event_->elaborate_st(des, scope, a2);
			if (st == 0) {
			      cerr << event_->get_fileline() << ": error: "
			              "unable to elaborate event expression."
			      << endl;
			      des->errors += 1;
			      return 0;
			}
			st->set_line(*this);
		  }
	    } else {
		  NetPDelay*de = new NetPDelay(delay, a2);
		  de->set_line(*this);
		  st = de;
	    }

	      /* And build up the complex statement. */
	    NetBlock*bl = new NetBlock(NetBlock::SEQU, 0);
	    bl->append(a1);
	    if (st) bl->append(st);
	    if (count_) bl->append(a2);
	    bl->set_line(*this);

	    return bl;
      }

      NetAssign*cur = new NetAssign(lv, rv);
      cur->set_line(*this);

      return cur;
}

/*
 * True if the l-value is a single element of a queue, dynamic or
 * associative array.
 */
static bool is_darray_element_(const NetAssign_*lv)
{
      return lv->word() && !lv->nest() && lv->sig()->darray_type();
}

/*
 * True if any component of an l-value concatenation is an element of a
 * queue, dynamic or associative array.
 */
static bool has_darray_element_(const NetAssign_*lval)
{
      for (auto cur = lval; cur; cur = cur->more)
	    if (is_darray_element_(cur) || is_darray_prop_element_(cur))
		  return true;
      return false;
}

/*
 * Elaborate non-blocking assignments. The statement is of the general
 * form:
 *
 *    <lval> <= #<delay> <rval> ;
 */
NetProc* PAssignNB::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      if (scope->in_func()) {
	    cerr << get_fileline() << ": error: functions cannot have non "
	            "blocking assignment statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (scope->in_final()) {
	    cerr << get_fileline() << ": error: final procedures cannot have "
		    "non blocking assignment statements." << endl;
	    des->errors += 1;
	    return 0;
      }

	// The variable that a write through a virtual interface assigns
	// is the member of the instance, even if the handle is automatic.
      NetProc*vif_proc;
      if (elaborate_vif_(des, scope, true, 0, vif_proc))
	    return vif_proc;

      if (scope->is_auto() && lval()->has_aa_term(des, scope)) {
	    cerr << get_fileline() << ": error: automatically allocated "
                    "variables may not be assigned values using non-blocking "
	            "assignments." << endl;
	    des->errors += 1;
	    return 0;
      }

	/* Elaborate the l-value. */
      NetAssign_*lv = elaborate_lval(des, scope);
      if (lv == 0) return 0;

	// IEEE 1800-2023 6.21 and 10.4.2: it is illegal to make
	// nonblocking assignments to elements of dynamically sized
	// array variables. Assigning the whole array is fine.
      if (has_darray_element_(lv)) {
	    cerr << get_fileline() << ": error: elements of dynamically sized arrays "
		    "may not be assigned values using non-blocking "
		    "assignments." << endl;
	    des->errors += 1;
	    delete_lval_list_(lv);
	    return 0;
      }

      if (scope->program_block() && lval_not_program_variable(lv)) {
	    cerr << get_fileline() << ": warning: Program non-blocking "
	            "assignments are not currently scheduled in the "
	            "Reactive-NBA region."
	         << endl;
      }

      const auto lval_info = get_lval_info(lv);

	// A class handle can be scheduled into a variable, but not yet
	// into a class property or an element of an array.
      if (lval_info.type == IVL_VT_CLASS &&
	  (lv->word() || lv->nest() || lv->get_property_idx() >= 0)) {
	    cerr << get_fileline() << ": sorry: Non-blocking assignment of "
		    "a class handle to a class property or an array element "
		    "is not supported." << endl;
	    des->errors += 1;
	    delete lv;
	    return 0;
      }

	// No other class property can be scheduled yet either.
      for (const NetAssign_*cur = lv ; cur ; cur = cur->more) {
	    if (cur->get_property_idx() < 0)
		  continue;
	    cerr << get_fileline() << ": sorry: Non-blocking assignment to a "
		    "class property is not supported." << endl;
	    des->errors += 1;
	    return 0;
      }

      NetExpr*rv = elaborate_rval_(des, scope, lv->net_type(),
				   lval_info.type, lval_info.width);
      if (rv == 0) return 0;

      NetExpr*delay = 0;
      if (delay_ != 0) {
	    ivl_assert(*this, count_ == 0 && event_ == 0);
	    delay = elaborate_delay_expr(delay_, des, scope);
      }

      NetExpr*count = 0;
      NetEvWait*event = 0;
      if (count_ != 0 || event_ != 0) {
	    if (count_ != 0) {
		  ivl_assert(*this, event_ != 0);
		  count = elab_and_eval(des, scope, count_, -1);
		  if (count == 0) {
			cerr << get_fileline() << ": Unable to elaborate "
			        "repeat expression." << endl;
			des->errors += 1;
			return 0;
		  }
	    }

            if (scope->is_auto() && event_->has_aa_term(des, scope)) {
                  cerr << get_fileline() << ": error: automatically "
                          "allocated variables may not be referenced "
                          "in intra-assignment event controls of "
                          "non-blocking assignments." << endl;
                  des->errors += 1;
                  return 0;
            }

	    if (event_->has_iff()) {
		  cerr << event_->get_fileline() << ": sorry: An iff qualifier"
			" in the event control of a non-blocking assignment"
			" is not currently supported." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    NetProc*st = event_->elaborate(des, scope);
	    if (st == 0) {
		  cerr << get_fileline() << ": unable to elaborate "
		          "event expression." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    event = dynamic_cast<NetEvWait*>(st) ;
	    if (event == 0) {
		  cerr << get_fileline() << ": sorry: The event of a class "
			"object is not supported in the event control of a "
			"non-blocking assignment." << endl;
		  des->errors += 1;
		  return 0;
	    }

	      // Some constant values are special.
	    if (const NetEConst*ce = dynamic_cast<NetEConst*>(count)) {
		  long val = ce->value().as_long();
		    // We only need the assignment statement.
		  if (val <= 0) {
			delete count;
			delete event;
			count = 0;
			event = 0;
		    // We only need the event.
		  } else if (val == 1) {
			delete count;
			count = 0;
		  }
	    }
      }

	/* All done with this node. Mark its line number and check it in. */
      NetAssignNB*cur = new NetAssignNB(lv, rv, event, count);
      cur->set_delay(delay);
      cur->set_line(*this);
      return cur;
}


/*
 * This is the elaboration method for a begin-end block. Try to
 * elaborate the entire block, even if it fails somewhere. This way I
 * get all the error messages out of it. Then, if I detected a failure
 * then pass the failure up.
 */
NetProc* PBlock::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      NetBlock::Type type;
      switch (bl_type_) {
	  case PBlock::BL_SEQ:
	    type = NetBlock::SEQU;
	    break;
	  case PBlock::BL_PAR:
	    type = NetBlock::PARA;
	    break;
	  case PBlock::BL_JOIN_NONE:
	    type = NetBlock::PARA_JOIN_NONE;
	    break;
	  case PBlock::BL_JOIN_ANY:
	    type = NetBlock::PARA_JOIN_ANY;
	    break;
	    // Added to remove a "type" uninitialized compiler warning.
	    // This should never be reached since all the PBlock enumeration
	    // cases are handled above.
	  default:
	    type = NetBlock::SEQU;
	    ivl_assert(*this, 0);
      }

      NetScope*nscope = 0;
      if (pscope_name() != 0) {
	    nscope = scope->child(hname_t(pscope_name()));
	    if (nscope == 0) {
		  cerr << get_fileline() << ": internal error: "
			"unable to find block scope " << scope_path(scope)
		       << "." << pscope_name() << endl;
		  des->errors += 1;
		  return 0;
	    }
	    ivl_assert(*this, nscope);
      }

      NetBlock*cur = new NetBlock(type, nscope);

      if (nscope) {
	      // Handle any variable initialization statements in this scope.
	      // For automatic scopes these statements need to be executed
	      // each time the block is entered, so add them to the main
	      // block. For static scopes, put them in a separate process
	      // that will be executed at the start of simulation.
	    if (nscope->is_auto()) {
		  for (unsigned idx = 0; idx < var_inits.size(); idx += 1) {
			NetProc*tmp = var_inits[idx]->elaborate(des, nscope);
			if (tmp) cur->append(tmp);
		  }
	    } else {
		  elaborate_var_inits_(des, nscope);
	    }
      }

      if (nscope == 0)
	    nscope = scope;

	// Handle the special case that the sequential block contains
	// only one statement. There is no need to keep the block node.
	// Also, don't elide named blocks, because they might be
	// referenced elsewhere.
      if ((type == NetBlock::SEQU) && (list_.size() == 1) &&
          (pscope_name() == 0)) {
	    ivl_assert(*this, list_[0]);
	    NetProc*tmp = list_[0]->elaborate(des, nscope);
	    return tmp;
      }

      if (type != NetBlock::SEQU)
	    des->fork_enter();

      for (unsigned idx = 0 ;  idx < list_.size() ;  idx += 1) {
	    ivl_assert(*this, list_[idx]);

	      // Detect the error that a super.new() statement is in the
	      // midst of a block. Report the error. Continue on with the
	      // elaboration so that other errors might be found.
	    if (const PChainConstructor*supernew = dynamic_cast<PChainConstructor*> (list_[idx])) {
	          if (debug_elaborate) {
		        cerr << get_fileline() << ": PBlock::elaborate: "
			     << "Found super.new statement, idx=" << idx << ", "
			     << " at " << supernew->get_fileline() << "."
			     << endl;
		  }
		  if (idx > 0) {
		        des->errors += 1;
			cerr << supernew->get_fileline() << ": error: "
			     << "super.new(...) must be the first statement in a block."
			     << endl;
		  }
	    }

	    NetProc*tmp = list_[idx]->elaborate(des, nscope);
	      // If the statement fails to elaborate, then simply
	      // ignore it. Presumably, the elaborate for the
	      // statement already generated an error message and
	      // marked the error count in the design so no need to
	      // do any of that here.
	    if (tmp == 0) {
		  continue;
	    }

	      // If the result turns out to be a noop, then skip it.
	    if (NetBlock*tbl = dynamic_cast<NetBlock*>(tmp))
		  if (tbl->proc_first() == 0) {
			delete tbl;
			continue;
		  }

	    cur->append(tmp);
      }

      if (type != NetBlock::SEQU)
	    des->fork_exit();

	// Update flags in parent scope.
      if (!nscope->is_const_func())
	    scope->is_const_func(false);
      if (nscope->calls_sys_task())
	    scope->calls_sys_task(true);

      cur->set_line(*this);
      if (nscope->is_auto() && !scope->is_auto()) {
	    NetBlock*block = new NetBlock(NetBlock::SEQU, 0);
	    NetAlloc*alloc = new NetAlloc(nscope);
	    NetFree*free = new NetFree(nscope);
	    alloc->set_line(*this);
	    free->set_line(*this);
	    block->set_line(*this);
	    block->append(alloc);
	    block->append(cur);
	    block->append(free);
	    return block;
      }
      return cur;
}

NetProc* PBreak::elaborate(Design*des, NetScope*) const
{
      if (!gn_system_verilog()) {
	    cerr << get_fileline() << ": error: "
		<< "'break' jump statement requires SystemVerilog." << endl;
	    des->errors += 1;
	    return nullptr;
      }


      NetBreak*res = new NetBreak;
      res->set_line(*this);
      return res;
}

static int test_case_width(Design*des, NetScope*scope, PExpr*pe,
			   PExpr::width_mode_t&mode)
{
      unsigned expr_width = pe->test_width(des, scope, mode);
      if (debug_elaborate) {
	    cerr << pe->get_fileline() << ": debug: test_width "
		 << "of case expression " << *pe
		 << endl;
	    cerr << pe->get_fileline() << ":        "
		 << "returns type=" << pe->expr_type()
		 << ", width="      << expr_width
		 << ", signed="     << pe->has_sign()
		 << ", mode="       << PExpr::width_mode_name(mode)
		 << endl;
      }
      return expr_width;
}

static NetExpr*elab_and_eval_case(Design*des, NetScope*scope, PExpr*pe,
				  bool context_is_real, bool context_unsigned,
				  unsigned context_width)
{
      if (context_unsigned)
	    pe->cast_signed(false);

      unsigned width = context_is_real ? pe->expr_width() : context_width;
      NetExpr*expr = pe->elaborate_expr(des, scope, width, PExpr::NO_FLAGS);
      if (expr == 0) return 0;

      if (context_is_real)
	    expr = cast_to_real(expr);

      eval_expr(expr, context_width);

      return expr;
}

/*
 * Elaborate a case statement.
 */
NetProc* PCase::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

	/* The type of the case expression and case item expressions is
	   determined according to the following rules:

	    - if any of the expressions is real, all the expressions are
	      evaluated as real (non-real expressions will be treated as
	      self-determined, then converted to real)

	    - otherwise if any of the expressions is unsigned, all the
	      expressions are evaluated as unsigned

	    - otherwise all the expressions are evaluated as signed

	   If the type is not real, the bit width is determined by the
	   largest self-determined width of any of the expressions. */

      PExpr::width_mode_t context_mode = PExpr::SIZED;
      unsigned context_width = test_case_width(des, scope, expr_, context_mode);
      bool context_is_real = (expr_->expr_type() == IVL_VT_REAL);
      bool context_unsigned = !expr_->has_sign();

      for (unsigned idx = 0; idx < items_->size(); idx += 1) {

	    PCase::Item*cur = (*items_)[idx];

	    for (list<PExpr*>::iterator idx_expr = cur->expr.begin()
		 ; idx_expr != cur->expr.end() ; ++idx_expr) {

		  PExpr*cur_expr = *idx_expr;
		  ivl_assert(*this, cur_expr);

		  PExpr::width_mode_t cur_mode = PExpr::SIZED;
		  unsigned cur_width = test_case_width(des, scope, cur_expr,
						       cur_mode);
		  if (cur_mode > context_mode)
			context_mode = cur_mode;
		  if (cur_width > context_width)
			context_width = cur_width;
		  if (cur_expr->expr_type() == IVL_VT_REAL)
			context_is_real = true;
		  if (!cur_expr->has_sign())
			context_unsigned = true;
	    }
      }

      if (context_is_real) {
	    context_width = 1;
	    context_unsigned = false;

      } else if (context_mode >= PExpr::LOSSLESS) {

	      /* Expressions may choose a different size if they are
		 in a lossless context, so we need to run through the
		 process again to get the final expression width. */

	    context_width = test_case_width(des, scope, expr_, context_mode);

	    for (unsigned idx = 0; idx < items_->size(); idx += 1) {

		  PCase::Item*cur = (*items_)[idx];

		  for (list<PExpr*>::iterator idx_expr = cur->expr.begin()
		       ; idx_expr != cur->expr.end() ; ++idx_expr) {

			PExpr*cur_expr = *idx_expr;
			ivl_assert(*this, cur_expr);

			unsigned cur_width = test_case_width(des, scope, cur_expr,
							     context_mode);
			if (cur_width > context_width)
			      context_width = cur_width;
		  }
	    }

	    if (context_width < integer_width)
		  context_width += 1;
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: case context is ";
	    if (context_is_real) {
		  cerr << "real" << endl;
	    } else {
		  cerr << (context_unsigned ? "unsigned" : "signed")
		       << " vector, width=" << context_width << endl;
	    }
      }
      NetExpr*expr = elab_and_eval_case(des, scope, expr_,
					context_is_real,
					context_unsigned,
					context_width);
      if (expr == 0) {
	    cerr << get_fileline() << ": error: Unable to elaborate this case"
		  " expression." << endl;
	    return 0;
      }

      if (is_whole_unpacked_array_expr(expr)) {
	    cerr << get_fileline() << ": error: a whole unpacked array "
		    "cannot be used as a case expression." << endl;
	    cerr << get_fileline() << ":      : use .size() or a "
		    "reduction method to get a scalar value." << endl;
	    des->errors += 1;
	    delete expr;
	    return 0;
      }

	/* Count the items in the case statement. Note that there may
	   be some cases that have multiple guards. Count each as a
	   separate item. */
      unsigned icount = 0;
      for (unsigned idx = 0 ;  idx < items_->size() ;  idx += 1) {
	    const PCase::Item*cur = (*items_)[idx];

	    if (cur->expr.empty())
		  icount += 1;
	    else
		  icount += cur->expr.size();
      }

      NetCase*res = new NetCase(quality_, type_, expr, icount);
      res->set_line(*this);

	/* Iterate over all the case items (guard/statement pairs)
	   elaborating them. If the guard has no expression, then this
	   is a "default" case. Otherwise, the guard has one or more
	   expressions, and each guard is a case. */
      unsigned inum = 0;
      for (unsigned idx = 0 ;  idx < items_->size() ;  idx += 1) {

	    ivl_assert(*this, inum < icount);
	    PCase::Item*cur = (*items_)[idx];

	    if (cur->expr.empty()) {
		    /* If there are no expressions, then this is the
		       default case. */
		  NetProc*st = 0;
		  if (cur->stat)
			st = cur->stat->elaborate(des, scope);

		  res->set_case(inum, 0, st);
		  inum += 1;

	    } else for (list<PExpr*>::iterator idx_expr = cur->expr.begin()
			      ; idx_expr != cur->expr.end() ; ++idx_expr) {

		    /* If there are one or more expressions, then
		       iterate over the guard expressions, elaborating
		       a separate case for each. (Yes, the statement
		       will be elaborated again for each.) */
		  PExpr*cur_expr = *idx_expr;
		  ivl_assert(*this, cur_expr);
		  NetExpr*gu = elab_and_eval_case(des, scope, cur_expr,
						  context_is_real,
						  context_unsigned,
						  context_width);

		  NetProc*st = 0;
		  if (cur->stat)
			st = cur->stat->elaborate(des, scope);

		  res->set_case(inum, gu, st);
		  inum += 1;
	    }
      }

      res->prune();

      return res;
}

NetProc* PChainConstructor::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PChainConstructor::elaborate: "
		 << "Elaborate constructor chain in scope=" << scope_path(scope) << endl;
      }

	// The scope is the <class>.new function, so scope->parent()
	// is the class. Use that to get the class type that we are
	// constructing.
      const NetScope*scope_class = scope->parent();
      const netclass_t*class_this = scope_class->class_def();
      ivl_assert(*this, class_this);

	// We also need the super-class.
      const netclass_t*class_super = class_this->get_super();
      if (class_super == 0) {
	    cerr << get_fileline() << ": error: "
		 << "Class " << class_this->get_name()
		 << " has no parent class for super.new constructor chaining." << endl;
	    des->errors += 1;
	    NetBlock*tmp = new NetBlock(NetBlock::SEQU, 0);
	    tmp->set_line(*this);
	    return tmp;
      }

	// Need the "this" variable for the current constructor. We're
	// going to pass this to the chained constructor.
      NetNet*var_this = scope->find_signal(perm_string::literal(THIS_TOKEN));

	// If super.new(...) is a user defined constructor, then call
	// it. This is a bit more complicated because there may be arguments.
      if (NetScope*new_scope = class_super->get_constructor()) {

	    int missing_parms = 0;
	    const NetFuncDef*def = new_scope->func_def();
	    ivl_assert(*this, def);

	    NetESignal*eres = new NetESignal(var_this);
	    vector<NetExpr*> parms (def->port_count());
	    parms[0] = eres;

	    auto args = map_named_args(des, def, parms_, 1);
	    for (size_t idx = 1 ; idx < parms.size() ; idx += 1) {
		  if (args[idx - 1]) {
			parms[idx] = elaborate_rval_expr(des, scope,
							 def->port(idx)->net_type(),
							 args[idx - 1], false);
			continue;
		  }

		  if (const NetExpr*tmp = def->port_defe(idx)) {
			parms[idx] = tmp->dup_expr();
			continue;
		  }

		  missing_parms += 1;
		  parms[idx] = 0;
	    }

	    if (missing_parms) {
		  cerr << get_fileline() << ": error: "
		       << "Missing " << missing_parms
		       << " arguments to constructor " << scope_path(new_scope) << "." << endl;
		  des->errors += 1;
	    }

	    NetEUFunc*tmp = new NetEUFunc(scope, new_scope, eres, parms, true);
	    tmp->set_line(*this);

	    NetAssign_*lval_this = new NetAssign_(var_this);
	    NetAssign*stmt = new NetAssign(lval_this, tmp);
	    stmt->set_line(*this);
	    return stmt;
      }

	// There is no constructor at all in the parent, so skip it.
      NetBlock*tmp = new NetBlock(NetBlock::SEQU, 0);
      tmp->set_line(*this);
      return tmp;
}

NetProc* PCondit::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      if (debug_elaborate)
	    cerr << get_fileline() << ":  PCondit::elaborate: "
		 << "Elaborate condition statement"
		 << " with conditional: " << *expr_ << endl;

	// Elaborate and try to evaluate the conditional expression.
      NetExpr*expr = elab_and_eval(des, scope, expr_, -1);
      if (expr == 0) {
	    cerr << get_fileline() << ": error: Unable to elaborate"
		  " condition expression." << endl;
	    des->errors += 1;
	    return 0;
      }

	// If the condition of the conditional statement is constant,
	// then look at the value and elaborate either the if statement
	// or the else statement. I don't need both. If there is no
	// else_ statement, then use an empty block as a noop.
      if (const NetEConst*ce = quality_ == IVL_CASE_QUALITY_BASIC
	  ? dynamic_cast<NetEConst*>(expr) : nullptr) {
	    verinum val = ce->value();
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": debug: Condition expression "
		       << "is a constant " << val << "." << endl;
	    }

	    verinum::V reduced = verinum::V0;
	    for (unsigned idx = 0 ;  idx < val.len() ;  idx += 1)
		  reduced = reduced | val[idx];

	    delete expr;
	    if (reduced == verinum::V1)
		  if (if_) {
			return if_->elaborate(des, scope);
		  } else {
			NetBlock*tmp = new NetBlock(NetBlock::SEQU, 0);
			tmp->set_line(*this);
			return tmp;
		  }
	    else if (else_)
		  return else_->elaborate(des, scope);
	    else
		  return new NetBlock(NetBlock::SEQU, 0);
      }

	// If the condition expression is more than 1 bits, then
	// generate a comparison operator to get the result down to
	// one bit. Turn <e> into <e> != 0;

      if (expr->expr_width() < 1) {
	    cerr << get_fileline() << ": internal error: "
		  "incomprehensible expression width (0)." << endl;
	    return 0;
      }

	// Make sure the condition expression evaluates to a condition.
      expr = condition_reduce(des, expr);

	// Well, I actually need to generate code to handle the
	// conditional, so elaborate.
      NetProc*i = if_? if_->elaborate(des, scope) : NULL;
      NetProc*e = else_? else_->elaborate(des, scope) : NULL;

	// Detect the special cases that the if or else statements are
	// empty blocks. If this is the case, remove the blocks as
	// null statements.
      if (const NetBlock*tmp = dynamic_cast<NetBlock*>(i)) {
	    if (tmp->proc_first() == 0) {
		  delete i;
		  i = 0;
	    }
      }

      if (const NetBlock*tmp = dynamic_cast<NetBlock*>(e)) {
	    if (tmp->proc_first() == 0) {
		  delete e;
		  e = 0;
	    }
      }

      NetCondit*res = new NetCondit(expr, i, e);
      res->set_quality(quality_continuation_ ? IVL_CASE_QUALITY_BASIC : quality_,
		       explicit_else_, quality_continuation_);
      res->set_line(*this);
      return res;
}

NetProc* PContinue::elaborate(Design*des, NetScope*) const
{
      if (!gn_system_verilog()) {
	    cerr << get_fileline() << ": error: "
		<< "'continue' jump statement requires SystemVerilog." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      NetContinue*res = new NetContinue;
      res->set_line(*this);
      return res;
}

/*
 * Test if the expression is a member of an interface that is accessed
 * through a virtual interface.
 */
static bool is_vif_member_expr(Design*des, NetScope*scope, const PExpr*expr)
{
      const PEIdent*ident = dynamic_cast<const PEIdent*>(expr);
      if (!ident || ident->path().size() < 2)
	    return false;
      symbol_search_results sr;
      symbol_search(ident, des, scope, ident->path(), ident->lexical_pos(),
		    &sr, SYMBOL_SEARCH_QUIET);
      return is_vif_member_path(sr);
}

NetProc* PCallTask::elaborate_sort_with_(Design*des, NetScope*scope) const
{
      perm_string method = peek_tail_name(path_);
      if (path_.size() < 2 || !path_.back().index.empty() ||
	  (method != "sort" && method != "rsort")) {
	    cerr << get_fileline() << ": error: A with clause on a task call"
		 << " requires an array sort or rsort method." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      perm_string item_name = perm_string::literal("item");
      if (!parms_.empty()) {
	    const auto&arg = parms_.front();
	    const PEIdent*id = dynamic_cast<const PEIdent*>(arg.parm);
	    if (parms_.size() != 1 || !arg.name.nil() || !id ||
		id->path().is_scoped() || id->path().size() != 1 ||
		!id->path().back().index.empty()) {
		  cerr << get_fileline() << ": error: " << method
		       << " expects a single iterator identifier." << endl;
		  des->errors += 1;
		  return nullptr;
	    }
	    item_name = id->path().back().name;
      }

      pform_scoped_name_t object_path = path_;
      object_path.name.pop_back();
      NetExpr::Ptr array;
      {
	    symbol_search_results sr;
	    symbol_search(this, des, scope, object_path, lexical_pos(), &sr);
	    if (sr.net && sr.net->type() == NetNet::REG
		&& dynamic_cast<const netuarray_t*>(sr.net->array_type()))
		  array.reset(new NetESignal(sr.net, nullptr));
	    else if (sr.net && sr.path_tail.size() == 1) {
		  const netclass_t*cls = dynamic_cast<const netclass_t*>(sr.type);
		  if (!cls && sr.net->net_type())
			cls = dynamic_cast<const netclass_t*>(sr.net->net_type());
		  if (cls) {
			perm_string pname = sr.path_tail.front().name;
			int pidx = cls->property_idx_from_name(pname);
			if (pidx >= 0 && !cls->get_prop_qual(pidx).test_static()) {
			      ivl_type_t ptype = cls->get_prop_type(pidx);
			      const netuarray_t*ut =
				    dynamic_cast<const netuarray_t*>(ptype);
			      if (ut && ut->static_dimensions().size() == 1) {
				    if (const char*access =
					cls->property_access_error(scope, pidx)) {
					  cerr << get_fileline() << ": error: "
					       << access << " property "
					       << cls->get_prop_name(pidx)
					       << " is not accessible in this context."
					       << " (scope=" << scope_path(scope) << ")"
					       << endl;
					  des->errors += 1;
					  return nullptr;
				    }
				    array.reset(new NetEProperty(sr.net, pidx, nullptr));
			      }
			}
		  }
	    }
      }
      if (!array) {
	    PEIdent object(object_path);
	    object.set_line(*this);
	    array.reset(elab_and_eval(des, scope, &object, -1));
      }
      if (!array) return nullptr;

      const auto*type = dynamic_cast<const netdarray_t*>(array->net_type());
      const auto*utype = dynamic_cast<const netuarray_t*>(array->net_type());
      const auto*prop = dynamic_cast<NetEProperty*>(array.get());
      const bool fixed_prop = utype && prop;
      if (dynamic_cast<const netassoc_t*>(type)) {
	    cerr << get_fileline() << ": error: The " << method
		 << "() method is not allowed for an associative array "
		 << "(IEEE1800-2017 7.12.2)." << endl;
	    des->errors += 1;
	    return nullptr;
      }
      if ((!type && !utype) ||
	  (utype && !(dynamic_cast<NetESignal*>(array.get()) || fixed_prop)) ||
	  (type && !(dynamic_cast<NetESignal*>(array.get()) || prop))) {
	    cerr << get_fileline() << ": error: " << method
		 << " with requires a queue or dynamic array variable." << endl;
	    des->errors += 1;
	    return nullptr;
      }
      if (utype && utype->static_dimensions().size() != 1) {
	    cerr << get_fileline() << ": sorry: " << method
		 << " with on a multidimensional array." << endl;
	    des->errors += 1;
	    return nullptr;
      }
      if (prop && prop->get_sig()->unpacked_dimensions() != 0) {
	    cerr << get_fileline() << ": sorry: " << method
		 << " with on a property of an array of objects." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      ivl_type_t element = type ? type->element_type() : utype->element_type();
      ivl_variable_type_t element_type = element->base_type();
      if (element_type != IVL_VT_REAL && element_type != IVL_VT_STRING &&
	  (!element->packed() || !type_is_vectorable(element_type))) {
	    cerr << get_fileline() << ": sorry: " << method
		 << " with only supports integral, real or string elements."
		 << endl;
	    des->errors += 1;
	    return nullptr;
      }

      NetNet*item = make_array_method_iterator(scope, *this, element, item_name);
      NetExpr::Ptr key(elab_and_eval(des, item->scope(), with_expr_.get(), -1));
      if (!key) return nullptr;
      ivl_variable_type_t key_type = key->expr_type();
      if ((key_type != IVL_VT_REAL && key_type != IVL_VT_STRING &&
	   !type_is_vectorable(key_type)) ||
	  is_whole_unpacked_array_expr(key.get())) {
	    cerr << get_fileline() << ": sorry: " << method
		 << " with only supports integral, real or string keys."
		 << endl;
	    des->errors += 1;
	    return nullptr;
      }

      bool descending = method == "rsort";
      if (fixed_prop && fixed_array_addr_swapped(utype))
	    descending = !descending;
      const char*name;
      if (type || fixed_prop)
	    name = descending ? "$ivl_darray_method$rsort"
			      : "$ivl_darray_method$sort";
      else
	    name = descending ? "$ivl_array_method$rsort"
			      : "$ivl_array_method$sort";
      NetSTask*sys = new NetSTask(name, IVL_SFUNC_AS_TASK_IGNORE,
				  {array.release(), key.release(), new NetESignal(item)});
      sys->set_line(*this);
      return sys;
}

/*
 * A method of an associative array called as a statement, other than
 * delete(). The functions of 7.9 are elaborated as a call whose value
 * is dropped (IEEE1800-2017 13.4.1). The ordering methods do not apply
 * to an associative array (7.12.2).
 */
NetProc* PCallTask::elaborate_assoc_method_(Design*des, NetScope*scope,
					    perm_string method_name) const
{
      if (is_array_ordering_method(method_name)) {
	    cerr << get_fileline() << ": error: The " << method_name
		 << "() method is not allowed for an associative array "
		 << "(IEEE1800-2017 7.12.2)." << endl;
	    des->errors += 1;
	    return new NetBlock(NetBlock::SEQU, 0);
      }

      if (is_array_locator_method(method_name) ||
	  is_array_reduction_method(method_name)) {
	    cerr << get_fileline() << ": sorry: The " << method_name
		 << "() method of an associative array is not yet supported."
		 << endl;
	    des->errors += 1;
	    return new NetBlock(NetBlock::SEQU, 0);
      }

      if (method_name != "num" && method_name != "size" &&
	  method_name != "exists" && method_name != "first" &&
	  method_name != "last" && method_name != "next" &&
	  method_name != "prev") {
	    cerr << get_fileline() << ": error: Method " << method_name
		 << " is not an associative array method." << endl;
	    des->errors += 1;
	    return new NetBlock(NetBlock::SEQU, 0);
      }

      if (!void_cast_) {
	    cerr << get_fileline() << ": warning: method function '"
		 << method_name << "' is being called as a task." << endl;
      }

	// These methods all return int. The value goes to a temporary
	// that is not used.
      auto rval = new PECallFunction(path_, parms_);
      rval->set_line(*this);
      NetExpr*rv = elaborate_rval_expr(des, scope, &netvector_t::atom2s32, rval);
      if (rv == nullptr)
	    return new NetBlock(NetBlock::SEQU, 0);
      NetNet*tmp = new NetNet(scope, scope->local_symbol(), NetNet::REG,
			      &netvector_t::atom2s32);
      tmp->set_line(*this);
      NetAssign*res = new NetAssign(new NetAssign_(tmp), rv);
      res->set_line(*this);
      return res;
}

NetProc* PCallTask::elaborate(Design*des, NetScope*scope) const
{
      if (path_.size() > 1 && peek_tail_name(path_)[0] != '$') {
	    symbol_search_results sr;
	    symbol_search(this, des, scope, path_, lexical_pos(), &sr,
			  SYMBOL_SEARCH_QUIET);
	    if (is_vif_member_path(sr)) {
		  cerr << get_fileline() << ": sorry: Calling a "
		       << (void_cast_ ? "function" : "task") << " through a"
		       << " virtual interface is not supported (" << path_ << ")."
		       << endl;
		  des->errors += 1;
		  return 0;
	    }
      }

      if (with_expr_)
	    return elaborate_sort_with_(des, scope);

      if (peek_tail_name(path_)[0] == '$') {
	    if (void_cast_)
		  return elaborate_non_void_function_(des, scope, path_.name);
	    else
		  return elaborate_sys(des, scope);
      } else {
	    return elaborate_usr(des, scope);
      }
}

/*
 * A call to a system task involves elaborating all the parameters,
 * then passing the list to the NetSTask object.
 *XXXX
 * There is a single special case in the call to a system
 * task. Normally, an expression cannot take an unindexed
 * memory. However, it is possible to take a system task parameter a
 * memory if the expression is trivial.
 */
NetProc* PCallTask::elaborate_sys(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      if (path_.size() > 1) {
	    cerr << get_fileline() << ": error: Hierarchical system task names"
		 << " make no sense: " << path_ << endl;
	    des->errors += 1;
      }

      unsigned parm_count = parms_.size();
      vector<NetExpr*>eparms (parm_count);

      perm_string name = peek_tail_name(path_);

      for (unsigned idx = 0 ;  idx < parm_count ;  idx += 1) {
	    auto &parm = parms_[idx];

	    // System functions don't have named parameters
	    if (!parm.name.nil()) {
		  cerr << parm.get_fileline() << ": error: "
		       << "The system task `" << name
		       << "` has no argument called `" << parm.name
		       << "`." << endl;
		  des->errors++;
	    }

	    eparms[idx] = elab_sys_task_arg(des, scope, name, idx,
					    parm.parm);
      }

	// Special case: Specify blocks and interconnects are turned off,
	// and this is an $sdf_annotate system task. There will be nothing for
	// $sdf to annotate, and the user is intending to turn the behavior
	// off anyhow, so replace the system task invocation with a no-op.
      if (gn_specify_blocks_flag == false && gn_interconnect_flag == false && name == "$sdf_annotate") {

	    cerr << get_fileline() << ": warning: Omitting $sdf_annotate() "
	         << "since specify blocks and interconnects are being omitted." << endl;
	    NetBlock*noop = new NetBlock(NetBlock::SEQU, scope);
	    noop->set_line(*this);
	    return noop;
      }

      if (name == "$cast") {
	    bool ok = parm_count == 2 && eparms[0] && eparms[1];
	    if (parm_count != 2) {
		  cerr << get_fileline() << ": error: The $cast task takes "
		       << "exactly two(2) arguments." << endl;
		  des->errors += 1;
	    }
	    if (!ok || !check_class_cast_args(des, this, eparms[0], eparms[1])) {
		  NetBlock*noop = new NetBlock(NetBlock::SEQU, scope);
		  noop->set_line(*this);
		  return noop;
	    }
      }

      scope->calls_sys_task(true);

      NetSTask*cur = new NetSTask(name, def_sfunc_as_task, eparms);
      cur->set_line(*this);
      return cur;
}

/*
 * A call to a user defined task is different from a call to a system
 * task because a user task in a netlist has no parameters: the
 * assignments are done by the calling thread. For example:
 *
 *  task foo;
 *    input a;
 *    output b;
 *    [...]
 *  endtask;
 *
 *  [...] foo(x, y);
 *
 * is really:
 *
 *  task foo;
 *    reg a;
 *    reg b;
 *    [...]
 *  endtask;
 *
 *  [...]
 *  begin
 *    a = x;
 *    foo;
 *    y = b;
 *  end
 */
NetProc* PCallTask::elaborate_usr(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      symbol_search_results search_results;
      NetScope *task = nullptr;
      NetScope *func_scope = nullptr;
      if (symbol_search(this, des, scope, path_, lexical_pos(),
			&search_results,
			SYMBOL_SEARCH_ALLOW_FORWARD_REFERENCE)) {
	    if (!search_results.require_non_type(
			this, des, "in a task or function call"))
		  return nullptr;

	    if (path_.class_scope && search_results.is_scope()
		&& search_results.scope->get_class_scope()) {
		  NetScope*method = search_results.scope;
		  NetExpr*this_expr = class_scope_method_this(*this, des, method,
							      path_);
		  if (!this_expr)
			return nullptr;
		  return elaborate_build_call_(des, scope, method, this_expr,
					       true);
	    }

	    if (search_results.is_scope()) {
		  if (search_results.scope->type() == NetScope::TASK)
			task = search_results.scope;
		  else if (search_results.scope->type() == NetScope::FUNC)
			func_scope = search_results.scope;
	    } else if (test_function_return_value(search_results)) {
		    // A recursive function call resolves to the function return
		    // variable. Its containing scope is the function being called.
		  func_scope = search_results.scope;
	    }

	      // A static method has no object to call a method of.
	    NetScope*callee = task ? task : func_scope;
	    const NetScope*caller = scope->get_class_scope()
		  ? find_method_containing_scope(*this, scope) : nullptr;
	    if (gn_system_verilog() && path_.size() == 1 && callee && caller
		&& is_own_class_method(scope, callee)
		&& caller->is_static_method()) {
		  NetExpr*this_expr = class_scope_method_this(*this, des, callee,
							      path_);
		  if (!this_expr)
			return nullptr;
		  return elaborate_build_call_(des, scope, callee, this_expr,
					       true);
	    }
      }

      if (!task) {
	      // For SystemVerilog this may be a few other things.
	    if (gn_system_verilog()) {
		    // This could be a method attached to a signal
		    // or defined in this object?
		  bool try_implicit_this = scope->get_class_scope() && path_.size() == 1;
		  NetProc *tmp = elaborate_method_(des, scope, try_implicit_this);
		  if (tmp) return tmp;
		    // Or it could be a function call ignoring the return?
		  if (func_scope)
			return elaborate_function_(des, scope, func_scope);
	    }

	    cerr << get_fileline() << ": error: Enable of unknown task "
		 << "``" << path_ << "''." << endl;
	    des->errors += 1;
	    return 0;
      }

      ivl_assert(*this, task);
      ivl_assert(*this, task->type() == NetScope::TASK);
      const NetTaskDef*def = task->task_def();
      if (def == 0) {
	    cerr << get_fileline() << ": internal error: task " << path_
		 << " doesn't have a definition in " << scope_path(scope)
		 << "." << endl;
	    des->errors += 1;
	    return 0;
      }
      ivl_assert(*this, def);

	/* In SystemVerilog a method calling another method in the
	 * current class needs to be elaborated as a method with an
	 * implicit this added.  */
      if (gn_system_verilog() && (path_.size() == 1)) {
	    if (is_own_class_method(scope, task)) {
		  NetProc *tmp = elaborate_method_(des, scope, true);
		  ivl_assert(*this, tmp);
		  return tmp;
	    }
      }

      unsigned parm_count = def->port_count();

	/* Handle non-automatic tasks with no parameters specially. There is
           no need to make a sequential block to hold the generated code. */
      if (parm_count == 0 && parms_.empty() && !task->is_auto()) {
	      // Check if a task call is allowed in this context.
	    test_task_calls_ok_(des, scope);

	    NetUTask*cur = new NetUTask(task);
	    cur->set_line(*this);
	    return cur;
      }

      return elaborate_build_call_(des, scope, task, 0);
}

/*
 * This private method is called to elaborate built-in methods. The
 * method_name is the detected name of the built-in method, and the
 * sys_task_name is the internal system-task name to use.
 */
NetProc* PCallTask::elaborate_sys_task_method_(Design*des, NetScope*scope,
					       NetNet*net,
					       perm_string method_name,
					       const char *sys_task_name,
					       const std::vector<perm_string> &parm_names) const
{
      NetESignal*sig = new NetESignal(net);
      sig->set_line(*this);

      unsigned nparms = parms_.size();
      bool bad_parms = false;

      vector<NetExpr*>argv (1 + nparms);
      argv[0] = sig;

      if (method_name == "delete") {
	    const netassoc_t*assoc =
		  dynamic_cast<const netassoc_t*>(net->darray_type());
	      // The associative array delete method takes an optional key.
	    if (assoc && nparms <= 1) {
		  if (nparms == 1) {
			if (parms_[0].parm == nullptr)
			      return new NetBlock(NetBlock::SEQU, 0);
			NetExpr*key = elab_assoc_key(des, scope, assoc,
						     parms_[0].parm);
			if (key == nullptr)
			      return new NetBlock(NetBlock::SEQU, 0);
			argv[1] = key;
		  }
		  NetSTask*sys = new NetSTask(nparms ? "$ivl_assoc_method$delete"
						     : sys_task_name,
					      IVL_SFUNC_AS_TASK_IGNORE, argv);
		  sys->set_line(*this);
		  return sys;
	    }
	      // The queue delete method takes an optional element.
	    if (net->queue_type() || assoc) {
		  if (nparms > 1)  {
			cerr << get_fileline() << ": error: queue delete() "
			     << "method takes zero or one argument." << endl;
			des->errors += 1;
			bad_parms = true;
		  }
	    } else if (nparms > 0) {
		  cerr << get_fileline() << ": error: darray delete() "
		       << "method takes no arguments." << endl;
		  des->errors += 1;
		  bad_parms = true;
	    }
      } else if (parm_names.size() != parms_.size()) {
	    cerr << get_fileline() << ": error: " << method_name
	         << "() method takes " << parm_names.size() << " arguments, got "
		 << parms_.size() << "." << endl;
	    des->errors++;
	    bad_parms = true;
      }

      if (bad_parms) return new NetBlock(NetBlock::SEQU, 0);

      auto args = map_named_args(des, parm_names, parms_);
      for (unsigned idx = 0 ; idx < nparms ; idx += 1) {
	    argv[idx + 1] = elab_sys_task_arg(des, scope, method_name,
					      idx, args[idx]);
      }

      NetSTask*sys = new NetSTask(sys_task_name, IVL_SFUNC_AS_TASK_IGNORE, argv);
      sys->set_line(*this);
      return sys;
}

NetProc* PCallTask::elaborate_sys_task_property_method_(Design*des, NetScope*scope,
							NetNet*net, int property_idx,
							perm_string method_name,
							const char *sys_task_name,
							const std::vector<perm_string> &parm_names) const
{
      NetEProperty*prop = new NetEProperty(net, property_idx, 0);
      prop->set_line(*this);

      unsigned nparms = parms_.size();
      bool bad_parms = false;

      vector<NetExpr*>argv (1 + nparms);
      argv[0] = prop;

      if (method_name == "delete") {
	    const netclass_t*cls = dynamic_cast<const netclass_t*>(net->net_type());
	    ivl_assert(*this, cls);
	    ivl_type_t pt = cls->get_prop_type(property_idx);
	    bool is_queue = pt && pt->base_type() == IVL_VT_QUEUE;
	    if (is_queue) {
		  if (nparms > 1)  {
			cerr << get_fileline() << ": error: queue delete() "
			     << "method takes zero or one argument." << endl;
			des->errors += 1;
			bad_parms = true;
		  }
	    } else if (nparms > 0 && dynamic_cast<const netassoc_t*>(pt)) {
		  cerr << get_fileline() << ": sorry: "
		       << "delete(index) of an associative array class "
		       << "property that is not static is not supported yet."
		       << endl;
		  des->errors += 1;
		  bad_parms = true;
	    } else if (nparms > 0) {
		  cerr << get_fileline() << ": error: darray delete() "
		       << "method takes no arguments." << endl;
		  des->errors += 1;
		  bad_parms = true;
	    }
      } else if (parm_names.size() != parms_.size()) {
	    cerr << get_fileline() << ": error: " << method_name
	         << "() method takes " << parm_names.size() << " arguments, got "
		 << parms_.size() << "." << endl;
	    des->errors++;
	    bad_parms = true;
      }

      if (bad_parms) return new NetBlock(NetBlock::SEQU, 0);

      auto args = map_named_args(des, parm_names, parms_);
      for (unsigned idx = 0 ; idx < nparms ; idx += 1) {
	    argv[idx + 1] = elab_sys_task_arg(des, scope, method_name,
					      idx, args[idx]);
      }

      NetSTask*sys = new NetSTask(sys_task_name, IVL_SFUNC_AS_TASK_IGNORE, argv);
      sys->set_line(*this);
      return sys;
}

/*
 * Common implementation for queue push/insert methods. The queue_base
 * expression is either a NetESignal or NetEProperty; use_darray
 * supplies the element type.
 */
NetProc* PCallTask::elaborate_queue_method_expr_(Design*des, NetScope*scope,
						 NetExpr*queue_base,
						 const netdarray_t*use_darray,
						 perm_string method_name,
						 const char *sys_task_name,
						 const std::vector<perm_string> &parm_names) const
{
      unsigned nparms = parms_.size();
	// insert() requires two arguments.
      if ((method_name == "insert") && (nparms != 2)) {
	    cerr << get_fileline() << ": error: " << method_name
		 << "() method requires two arguments." << endl;
	    des->errors += 1;
      }
	// push_front() and push_back() require one argument.
      if ((method_name != "insert") && (nparms != 1)) {
	    cerr << get_fileline() << ": error: " << method_name
		 << "() method requires a single argument." << endl;
	    des->errors += 1;
      }
      ivl_type_t element_type = use_darray->element_type();
      unsigned expected_nparms = method_name == "insert" ? 2 : 1;
      vector<NetExpr*>argv (expected_nparms+1);
      argv[0] = queue_base;

      auto args = map_named_args(des, parm_names, parms_);
      if (method_name != "insert") {
	    if (nparms == 0 || !args[0]) {
		  argv[1] = nullptr;
		  cerr << get_fileline() << ": error: " << method_name
		       << "() methods first argument is missing." << endl;
		  des->errors += 1;
	    } else {
		  argv[1] = elaborate_rval_expr(des, scope, element_type,
						args[0]);
	    }
      } else {
	    if (nparms == 0 || !args[0]) {
		  argv[1] = nullptr;
		  cerr << get_fileline() << ": error: " << method_name
		       << "() methods first argument is missing." << endl;
		  des->errors += 1;
	    } else {
		  argv[1] = elaborate_rval_expr(des, scope,
						netvector_t::integer_type(),
						args[0]);
	    }

	    if (nparms < 2 || !args[1]) {
		  argv[2] = nullptr;
		  cerr << get_fileline() << ": error: " << method_name
		       << "() methods second argument is missing." << endl;
		  des->errors += 1;
	    } else {
		  argv[2] = elaborate_rval_expr(des, scope, element_type,
						args[1]);
	    }
      }

      NetSTask*sys = new NetSTask(sys_task_name, IVL_SFUNC_AS_TASK_IGNORE, argv);
      sys->set_line(*this);
      return sys;
}

/*
 * This private method is called to elaborate queue push methods. The
 * sys_task_name is the internal system-task name to use.
 */
NetProc* PCallTask::elaborate_queue_method_(Design*des, NetScope*scope,
					    NetNet*net,
					    perm_string method_name,
					    const char *sys_task_name,
					    const std::vector<perm_string> &parm_names) const
{
      NetESignal*sig = new NetESignal(net);
      sig->set_line(*this);

      const netdarray_t*use_darray = net->darray_type();
      ivl_assert(*this, use_darray);

      return elaborate_queue_method_expr_(des, scope, sig, use_darray,
					  method_name, sys_task_name,
					  parm_names);
}

NetProc* PCallTask::elaborate_queue_property_method_(Design*des, NetScope*scope,
						     NetNet*net, int property_idx,
						     perm_string method_name,
						     const char *sys_task_name,
						     const std::vector<perm_string> &parm_names) const
{
      const netclass_t*cls = dynamic_cast<const netclass_t*>(net->net_type());
      ivl_assert(*this, cls);
      ivl_type_t ptype = cls->get_prop_type(property_idx);
      const netdarray_t*use_darray = dynamic_cast<const netdarray_t*>(ptype);
      ivl_assert(*this, use_darray);

      NetEProperty*prop = new NetEProperty(net, property_idx, 0);
      prop->set_line(*this);

      return elaborate_queue_method_expr_(des, scope, prop, use_darray,
					  method_name, sys_task_name,
					  parm_names);
}

/*
 * This is used for array/queue function methods called as tasks.
 */
NetProc* PCallTask::elaborate_method_func_expr_(NetScope*scope,
						NetExpr*queue_base,
						ivl_type_t type,
						perm_string method_name,
						const char*sys_task_name) const
{
      if (!void_cast_) {
	    cerr << get_fileline() << ": warning: method function '"
		 << method_name << "' is being called as a task." << endl;
      }

	// Generate the function.
      NetESFunc*sys_expr = new NetESFunc(sys_task_name, type, 1);
      sys_expr->set_line(*this);
      sys_expr->parm(0, queue_base);
	// Create a L-value that matches the function return type.
      NetNet*tmp;
      tmp = new NetNet(scope, scope->local_symbol(), NetNet::REG, type);
      tmp->set_line(*this);
      NetAssign_*lv = new NetAssign_(tmp);
	// Generate an assign to the fake L-value.
      NetAssign*cur = new NetAssign(lv, sys_expr);
      cur->set_line(*this);
      return cur;
}

NetProc* PCallTask::elaborate_method_func_(NetScope*scope,
                                           NetNet*net,
					   ivl_type_t type,
					   perm_string method_name,
                                           const char*sys_task_name) const
{
      NetESignal*arg = new NetESignal(net);
      arg->set_line(*this);
      return elaborate_method_func_expr_(scope, arg, type,
					 method_name, sys_task_name);
}

NetProc* PCallTask::elaborate_method_property_func_(NetScope*scope,
						    NetNet*net, int property_idx,
						    ivl_type_t type,
						    perm_string method_name,
						    const char*sys_task_name) const
{
      NetEProperty*prop = new NetEProperty(net, property_idx, 0);
      prop->set_line(*this);
      return elaborate_method_func_expr_(scope, prop, type,
					 method_name, sys_task_name);
}

NetProc* PCallTask::elaborate_method_(Design*des, NetScope*scope,
                                      bool add_this_flag) const
{
      pform_name_t use_path = path_.name;
      perm_string method_name = peek_tail_name(use_path);
      use_path.pop_back();

	/* Add the implicit this reference when requested. */
      if (add_this_flag) {
	    ivl_assert(*this, use_path.empty());
	    use_path.push_front(name_component_t(perm_string::literal(THIS_TOKEN)));
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PCallTask::elaborate_method_: "
		 << "use_path=" << use_path
		 << ", method_name=" << method_name
		 << ", add_this_flag=" << add_this_flag
		 << endl;
      }

	// There is no signal to search for so this cannot be a method.
      if (use_path.empty()) return 0;

	// Search for an object using the use_path. This should
	// resolve to a class object. Note that the "this" symbol
	// (internally represented as "@") is handled by there being a
	// "this" object in the instance scope.
      symbol_search_results sr;
      pform_scoped_name_t object_path = path_;
      object_path.name = use_path;
      symbol_search(this, des, scope, object_path, lexical_pos(), &sr);

      NetNet*net = sr.net;
      if (net == 0)
	    return 0;

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PCallTask::elaborate_method_: "
		 << "Try to match method " << method_name
		 << " of object " << net->name()
		 << "." << endl;
	    if (net->net_type())
		  cerr << get_fileline() << ": PCallTask::elaborate_method_: "
		       << net->name() << ".net_type() --> "
		       << *net->net_type() << endl;
	    cerr << get_fileline() << ": PCallTask::elaborate_method_: "
		 << net->name() << ".data_type() --> " << net->data_type() << endl;
      }

	// Class handle with one path_tail component: queue/darray property method
	// e.g.  c.q.push_back(x)  =>  sr.path_tail = {q}, method_name = push_back
      if (sr.path_tail.size() == 1) {
	    const netclass_t*cls = dynamic_cast<const netclass_t*>(sr.type);
	    if (!cls && net->net_type()) {
		  cls = dynamic_cast<const netclass_t*>(net->net_type());
		}
	    if (cls) {
		  perm_string prop_name = sr.path_tail.front().name;
		  int pidx = cls->property_idx_from_name(prop_name);
		  if (pidx >= 0) {
			if (const char*access = cls->property_access_error(scope, pidx)) {
			      cerr << get_fileline() << ": error: "
				   << access << " property " << cls->get_prop_name(pidx)
				   << " is not accessible in this context."
				   << " (scope=" << scope_path(scope) << ")" << endl;
			      des->errors += 1;
			      NetBlock*nop = new NetBlock(NetBlock::SEQU, 0);
			      nop->set_line(*this);
			      return nop;
			}
			ivl_type_t ptype = cls->get_prop_type(pidx);
			if (ptype &&
			    (dynamic_cast<const netqueue_t*>(ptype) ||
			     ptype->base_type() == IVL_VT_DARRAY)) {
			      const netqueue_t*queue = dynamic_cast<const netqueue_t*>(ptype);
			      const netdarray_t*use_darray = dynamic_cast<const netdarray_t*>(ptype);
			      ivl_assert(*this, use_darray);

				// Methods of an associative array property,
				// other than delete().
			      if (dynamic_cast<const netassoc_t*>(ptype) &&
				  method_name != "delete")
				    return elaborate_assoc_method_(des, scope, method_name);

			      NetNet*static_net = nullptr;
			      if (cls->get_prop_qual(pidx).test_static()) {
				    perm_string pname = lex_strings.make(cls->get_prop_name(pidx));
				    static_net = cls->find_static_property(pname);
				    ivl_assert(*this, static_net);
			      }

			      if (queue && method_name == "push_back") {
				    static const std::vector<perm_string> parm_names = {
					  perm_string::literal("item")
				    };
				    if (static_net)
					  return elaborate_queue_method_(des, scope, static_net,
									method_name,
									"$ivl_queue_method$push_back",
									parm_names);
				    return elaborate_queue_property_method_(des, scope, net, pidx,
									    method_name,
									    "$ivl_queue_method$push_back",
									    parm_names);
			      }
			      if (queue && method_name == "push_front") {
				    static const std::vector<perm_string> parm_names = {
					  perm_string::literal("item")
				    };
				    if (static_net)
					  return elaborate_queue_method_(des, scope, static_net,
									method_name,
									"$ivl_queue_method$push_front",
									parm_names);
				    return elaborate_queue_property_method_(des, scope, net, pidx,
									    method_name,
									    "$ivl_queue_method$push_front",
									    parm_names);
			      }
			      if (queue && method_name == "insert") {
				    static const std::vector<perm_string> parm_names = {
					  perm_string::literal("index"),
					  perm_string::literal("item")
				    };
				    if (static_net)
					  return elaborate_queue_method_(des, scope, static_net,
									method_name,
									"$ivl_queue_method$insert",
									parm_names);
				    return elaborate_queue_property_method_(des, scope, net, pidx,
									    method_name,
									    "$ivl_queue_method$insert",
									    parm_names);
			      }
			      if (queue && method_name == "pop_front") {
				    if (static_net)
					  return elaborate_method_func_(scope, static_net,
									use_darray->element_type(),
									method_name,
									"$ivl_queue_method$pop_front");
				    return elaborate_method_property_func_(scope, net, pidx,
									   use_darray->element_type(),
									   method_name,
									   "$ivl_queue_method$pop_front");
			      }
			      if (queue && method_name == "pop_back") {
				    if (static_net)
					  return elaborate_method_func_(scope, static_net,
									use_darray->element_type(),
									method_name,
									"$ivl_queue_method$pop_back");
				    return elaborate_method_property_func_(scope, net, pidx,
									   use_darray->element_type(),
									   method_name,
									   "$ivl_queue_method$pop_back");
			      }
			      if (method_name == "delete") {
				    static const std::vector<perm_string> parm_names = {
					  perm_string::literal("index")
				    };
				    if (static_net)
					  return elaborate_sys_task_method_(des, scope, static_net,
									    method_name,
									    "$ivl_darray_method$delete",
									    parm_names);
				    return elaborate_sys_task_property_method_(des, scope, net, pidx,
									       method_name,
									       "$ivl_darray_method$delete",
									       parm_names);
			      }
			      if (method_name == "size") {
				    if (static_net)
					  return elaborate_method_func_(scope, static_net,
									&netvector_t::atom2s32,
									method_name, "$size");
				    return elaborate_method_property_func_(scope, net, pidx,
									   &netvector_t::atom2s32,
									   method_name, "$size");
			      }
			      if (method_name == "reverse") {
				    static const std::vector<perm_string> parm_names;
				    if (static_net)
					  return elaborate_sys_task_method_(des, scope, static_net,
									    method_name,
									    "$ivl_darray_method$reverse",
									    parm_names);
				    return elaborate_sys_task_property_method_(des, scope, net, pidx,
									       method_name,
									       "$ivl_darray_method$reverse",
									       parm_names);
			      }
			      if (method_name == "sort") {
				    static const std::vector<perm_string> parm_names;
				    if (static_net)
					  return elaborate_sys_task_method_(des, scope, static_net,
									    method_name,
									    "$ivl_darray_method$sort",
									    parm_names);
				    return elaborate_sys_task_property_method_(des, scope, net, pidx,
									       method_name,
									       "$ivl_darray_method$sort",
									       parm_names);
			      }
			      if (method_name == "rsort") {
				    static const std::vector<perm_string> parm_names;
				    if (static_net)
					  return elaborate_sys_task_method_(des, scope, static_net,
									    method_name,
									    "$ivl_darray_method$rsort",
									    parm_names);
				    return elaborate_sys_task_property_method_(des, scope, net, pidx,
									       method_name,
									       "$ivl_darray_method$rsort",
									       parm_names);
			      }
			      if (method_name == "shuffle") {
				    static const std::vector<perm_string> parm_names;
				    if (static_net)
					  return elaborate_sys_task_method_(des, scope, static_net,
									    method_name,
									    "$ivl_darray_method$shuffle",
									    parm_names);
				    return elaborate_sys_task_property_method_(des, scope, net, pidx,
									       method_name,
									       "$ivl_darray_method$shuffle",
									       parm_names);
			      }
			}

			const netuarray_t* uarray =
			      dynamic_cast<const netuarray_t*>(ptype);
			if (uarray && !cls->get_prop_qual(pidx).test_static() &&
			    uarray->static_dimensions().size() == 1 &&
			    is_array_ordering_method(method_name)) {
			      ivl_type_t element = uarray->element_type();
			      ivl_variable_type_t ebase = element->base_type();
			      if (ebase == IVL_VT_BOOL || ebase == IVL_VT_LOGIC ||
				  ebase == IVL_VT_REAL || ebase == IVL_VT_STRING) {
				    const char*task_name = nullptr;
				    if (method_name == "reverse")
					  task_name = "$ivl_darray_method$reverse";
				    else if (method_name == "shuffle")
					  task_name = "$ivl_darray_method$shuffle";
				    else {
					  bool descending = method_name == "rsort";
					  if (fixed_array_addr_swapped(uarray))
						descending = !descending;
					  task_name = descending
						? "$ivl_darray_method$rsort"
						: "$ivl_darray_method$sort";
				    }
				    static const std::vector<perm_string> parm_names;
				    return elaborate_sys_task_property_method_(des, scope, net, pidx,
									       method_name,
									       task_name, parm_names);
			      }
			}

			  /* Property is a class handle (not queue/darray).
			     Find the method in that class and build the call
			     using a property-access expression as "this". */
			if (const netclass_t*prop_class = dynamic_cast<const netclass_t*>(ptype)) {
			      NetScope*task = prop_class->method_from_name(method_name);
			      if (task == 0) {
				    cerr << get_fileline() << ": error: "
					 << "Can't find task " << method_name
					 << " in class " << prop_class->get_name() << endl;
				    des->errors += 1;
				    return 0;
			      }
			      NetExpr*use_this;
			      if (cls->get_prop_qual(pidx).test_static()) {
				    perm_string pname = lex_strings.make(cls->get_prop_name(pidx));
				    NetNet*static_net = cls->find_static_property(pname);
				    ivl_assert(*this, static_net);
				    NetESignal*sig = new NetESignal(static_net);
				    sig->set_line(*this);
				    use_this = sig;
			      } else {
				    NetEProperty*prop = new NetEProperty(net, pidx);
				    prop->set_line(*this);
				    use_this = prop;
			      }
			      return elaborate_build_call_(des, scope, task, use_this, false);
			}
		  }
	    }
      }

      // Is this a method of a "string" type?
      if (dynamic_cast<const netstring_t*>(net->net_type())) {
	    if (method_name == "itoa") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("i")
		  };
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_string_method$itoa",
						    parm_names);
	    } else if (method_name == "hextoa") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("i")
		  };
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_string_method$hextoa",
						    parm_names);
	    } else if (method_name == "octtoa") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("i")
		  };
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_string_method$octtoa",
						    parm_names);
	    } else if (method_name == "bintoa") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("i")
		  };
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_string_method$bintoa",
						    parm_names);
	    } else if (method_name == "realtoa") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("r")
		  };
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_string_method$realtoa",
						    parm_names);
	    }
      }

	// Methods of an associative array, other than delete().
      if (dynamic_cast<const netassoc_t*>(net->darray_type()) &&
	  sr.path_tail.empty() && sr.path_head.back().index.empty() &&
	  method_name != "delete")
	    return elaborate_assoc_method_(des, scope, method_name);

	// Is this a delete method for dynamic arrays or queues?
      if (net->darray_type()) {
	    if (method_name == "delete") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("index")
		  };
		  return elaborate_sys_task_method_(des, scope, net, method_name,
		                                    "$ivl_darray_method$delete",
						    parm_names);
	    } else if (method_name == "size") {
		    // This returns an int. It could be removed, but keep for now.
		  return elaborate_method_func_(scope, net,
		                                &netvector_t::atom2s32,
		                                method_name, "$size");
	    } else if (method_name == "reverse") {
		  static const std::vector<perm_string> parm_names;
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_darray_method$reverse",
						    parm_names);
	    } else if (method_name == "sort") {
		  static const std::vector<perm_string> parm_names;
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_darray_method$sort",
						    parm_names);
	    } else if (method_name == "rsort") {
		  static const std::vector<perm_string> parm_names;
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_darray_method$rsort",
						    parm_names);
	    } else if (method_name == "shuffle") {
		  static const std::vector<perm_string> parm_names;
		  return elaborate_sys_task_method_(des, scope, net, method_name,
						    "$ivl_darray_method$shuffle",
						    parm_names);
	    }
      }

	/* Array ordering methods for fixed-size unpacked arrays. */
      if (const netuarray_t*utype = dynamic_cast<const netuarray_t*>(net->array_type())) {
	    if (net->type() == NetNet::REG && utype->static_dimensions().size() == 1) {
		  const char*name = nullptr;
		  if (method_name == "reverse") name = "$ivl_array_method$reverse";
		  else if (method_name == "sort") name = "$ivl_array_method$sort";
		  else if (method_name == "rsort") name = "$ivl_array_method$rsort";
		  else if (method_name == "shuffle") name = "$ivl_array_method$shuffle";
		  if (name) {
			NetSTask*sys = new NetSTask(name, IVL_SFUNC_AS_TASK_IGNORE,
						    {new NetESignal(net, nullptr)});
			sys->set_line(*this);
			return sys;
		  }
	    }
      }

      if (net->queue_type()) {
	    if (method_name == "push_back") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("item")
		  };

		  return elaborate_queue_method_(des, scope, net, method_name,
						 "$ivl_queue_method$push_back",
						 parm_names);
	    } else if (method_name == "push_front") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("item")
		  };

		  return elaborate_queue_method_(des, scope, net, method_name,
						 "$ivl_queue_method$push_front",
						 parm_names);
	    } else if (method_name == "insert") {
		  static const std::vector<perm_string> parm_names = {
			perm_string::literal("index"),
			perm_string::literal("item")
		  };

		  return elaborate_queue_method_(des, scope, net, method_name,
						 "$ivl_queue_method$insert",
						 parm_names);
	    } else if (method_name == "pop_front") {
		  const netdarray_t*use_darray = net->darray_type();
		  return elaborate_method_func_(scope, net,
		                                use_darray->element_type(),
		                                method_name,
		                                "$ivl_queue_method$pop_front");
	    } else if (method_name == "pop_back") {
		  const netdarray_t*use_darray = net->darray_type();
		  return elaborate_method_func_(scope, net,
		                                use_darray->element_type(),
		                                method_name,
		                                "$ivl_queue_method$pop_back");
	    }
      }

      if (const netclass_t*class_type = dynamic_cast<const netclass_t*>(sr.type)) {
	    NetScope*task = class_type->method_from_name(method_name);
	    if (task == 0 && method_name == "srandom") {
		    // IEEE 1800 18.13.3: built-in srandom(int seed). Icarus
		    // has no per-object random state, so accept the call
		    // and ignore it.
		  if (parms_.size() != 1) {
			cerr << get_fileline() << ": error: "
			     << "srandom() takes exactly one argument." << endl;
			des->errors += 1;
			return 0;
		  }
		  cerr << get_fileline() << ": warning: "
		       << "srandom() is not supported; the call is ignored."
		       << endl;
		  NetBlock*nop = new NetBlock(NetBlock::SEQU, 0);
		  nop->set_line(*this);
		  return nop;
	    }
	    if (task == 0) {
		    // If an implicit this was added it is not an error if we
		    // don't find a method. It might actually be a call to a
		    // function outside of the class.
		  if (!add_this_flag) {
			cerr << get_fileline() << ": error: "
			     << "Can't find task " << method_name
			     << " in class " << class_type->get_name() << endl;
			des->errors += 1;
		  }
		  return 0;
	    }

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PCallTask::elaborate_method_: "
		       << "Elaborate " << class_type->get_name()
		       << " method " << task->basename() << endl;
	    }

	    /* Preserve the resolved object path, including an implicit this,
	     * when rebuilding a non-void function call as an expression. */
	    if (task->type() == NetScope::FUNC &&
		!task->func_def()->is_void()) {
		  use_path.push_back(name_component_t(method_name));
		  return elaborate_non_void_function_(des, scope, use_path);
	    }

	    NetESignal*use_this = new NetESignal(net);
	    use_this->set_line(*this);

	    // A call through super is not virtual.
	    bool nonvirtual = use_path.back().name == "#";
	    return elaborate_build_call_(des, scope, task, use_this, nonvirtual);
      }

      return 0;
}

/*
 * If during elaboration we determine (for sure) that we are calling a
 * task (and not just a void function) then this method tests if that
 * task call is allowed in the current context. If so, return true. If
 * not, print an error message and return false;
 */
bool PCallTask::test_task_calls_ok_(Design*des, const NetScope*scope) const
{
      if (scope->in_func()) {
	    cerr << get_fileline() << ": error: Functions cannot enable/call "
	            "tasks." << endl;
	    des->errors += 1;
	    return false;
      }

      if (scope->in_final()) {
	    cerr << get_fileline() << ": error: final procedures cannot "
	            "enable/call tasks." << endl;
	    des->errors += 1;
	    return false;
      }

      return true;
}

NetProc *PCallTask::elaborate_non_void_function_(Design *des, NetScope *scope,
						 const pform_name_t &cpath) const
{
	// Generate a function call version of this task call.
      pform_scoped_name_t call_path = path_;
      call_path.name = cpath;
      auto rval = new PECallFunction(call_path, parms_);
      rval->set_line(*this);
	// Generate an assign to nothing.
      auto tmp = new PAssign(nullptr, rval);
      tmp->set_line(*this);
      if (!void_cast_) {
	    cerr << get_fileline() << ": warning: User function '"
		 << peek_tail_name(cpath) << "' is being called as a task." << endl;
      }

	// Elaborate the assignment to a dummy variable.
      return tmp->elaborate(des, scope);
}

NetProc *PCallTask::elaborate_function_(
      Design *des, NetScope *scope, NetScope *func_scope) const
{
      ivl_assert(*this, func_scope);
      ivl_assert(*this, func_scope->type() == NetScope::FUNC);

	// The function signals might not have been elaborated yet.
      if (func_scope->elab_stage() < 2) {
	    func_scope->need_const_func(true);
	    const PFunction *pfunc = func_scope->func_pform();
	    ivl_assert(*this, pfunc);
	    pfunc->elaborate_sig(des, func_scope);
      }
      NetFuncDef *func = func_scope->func_def();
      ivl_assert(*this, func);

      if (gn_system_verilog() && func->is_void())
	    return elaborate_void_function_(des, scope, func);

      return elaborate_non_void_function_(des, scope, path_.name);
}

NetProc* PCallTask::elaborate_void_function_(Design*des, NetScope*scope,
					     NetFuncDef*def) const
{
      NetScope*dscope = def->scope();

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PCallTask::elaborate_void_function_: "
		 << "function void " << scope_path(dscope)
		 << endl;
      }

	// If we haven't already elaborated the function, do so now.
	// This allows elaborate_build_call_ to elide the function call
	// if the function body is empty.
      if (dscope->elab_stage() < 3) {
	    const PFunction*pfunc = dscope->func_pform();
	    ivl_assert(*this, pfunc);
	    pfunc->elaborate(des, dscope);
      }
      return elaborate_build_call_(des, scope, dscope, 0);
}

NetProc* PCallTask::elaborate_build_call_(Design*des, NetScope*scope,
					  NetScope*task, NetExpr*use_this,
					  bool nonvirtual) const
{
      const NetBaseDef*def = 0;
      if (task->type() == NetScope::TASK) {
	    def = task->task_def();

	      // OK, this is certainly a TASK that I'm calling. Make
	      // sure that is OK where I am. Even if this test fails,
	      // continue with the elaboration as if it were OK so
	      // that we can catch more errors.
	    test_task_calls_ok_(des, scope);

	    if (void_cast_) {
		  cerr << get_fileline() << ": error: void casting user task '"
		       << peek_tail_name(path_) << "' is not allowed." << endl;
		  des->errors++;
	    }

      } else if (task->type() == NetScope::FUNC) {
	    const NetFuncDef*tmp = task->func_def();
	    if (!tmp->is_void())
		  return elaborate_non_void_function_(des, scope, path_.name);
	    def = tmp;

	    if (void_cast_) {
		  cerr << get_fileline() << ": error: void casting user void function '"
		       << peek_tail_name(path_) << "' is not allowed." << endl;
		  des->errors++;
	    }
      } else {
	    cerr << get_fileline() << ": error: trying to generate a call to '"
	         << peek_tail_name(path_) << "' which is not a task of function." << endl;
	    des->errors++;
	    return nullptr;
      }

	/* The caller has checked the parms_ size to make sure it
	   matches the task definition, so we can just use the task
	   definition to get the parm_count. */

      unsigned parm_count = def->port_count();

	/* A call to a virtual method is bound to the virtual
	   declaration, which dispatches to the override that matches
	   the class of the object. The arguments are passed to the
	   ports of the declaration, which are the same as the ports of
	   the method found above. */
      NetScope*callee = task;
      const NetBaseDef*pdef = def;
      if (!nonvirtual) {
	    if (NetScope*root = netclass_t::virtual_root(task)) {
		  callee = root;
		  if (root->type() == NetScope::TASK)
			pdef = root->task_def();
		  else
			pdef = root->func_def();
	    }
      }

      if (parms_.size() > parm_count) {
	    cerr << get_fileline() << ": error: "
		 << "Too many arguments (" << parms_.size()
		 << ", expecting " << parm_count << ")"
		 << " in call to task." << endl;
	    des->errors += 1;
      }

      unsigned int off = use_this ? 1 : 0;
      auto args = map_named_args(des, def, parms_, off);

      NetBlock*block = new NetBlock(NetBlock::SEQU, 0);
      block->set_line(*this);

	/* Detect the case where the definition of the task is known
	   empty. In this case, we need not bother with calls to the
	   task, all the assignments, etc. Just return a no-op. A virtual
	   method must keep its call even if its body is empty, as the call
	   dispatches to the override that matches the class of the object. */

      if (const NetBlock*tp = dynamic_cast<const NetBlock*>(def->proc())) {
	    if (tp->proc_first() == 0 && callee == task
		&& (nonvirtual || !netclass_t::virtual_root(task))) {
		  if (debug_elaborate) {
			cerr << get_fileline() << ": PCallTask::elaborate_build_call_: "
			     << "Eliding call to empty task " << task->basename() << endl;
		  }
		  return block;
	    }
      }

        /* If this is an automatic task, generate a statement to
           allocate the local storage. */

      if (task->is_auto()) {
	    NetAlloc*ap = new NetAlloc(callee);
	    ap->set_line(*this);
	    block->append(ap);
      }

	/* If this is a method call, then the use_this pointer will
	   have an expression for the "this" argument. The "this"
	   argument is the first argument of any method, so emit it
	   here. */

      if (use_this) {
	    ivl_assert(*this, def->port_count() >= 1);
	    NetNet*port = pdef->port(0);
	    ivl_assert(*this, port->port_type()==NetNet::PINPUT);

	    NetAssign_*lv = new NetAssign_(port);
	    NetAssign*pr = new NetAssign(lv, use_this);
	    pr->set_line(*this);
	    block->append(pr);
      }

	/* Generate assignment statement statements for the input and
	   INOUT ports of the task. These are managed by writing
	   assignments with the task port the l-value and the passed
	   expression the r-value. We know by definition that the port
	   is a reg type, so this elaboration is pretty obvious. */

      for (unsigned int idx = off; idx < parm_count; idx++) {
	    size_t parms_idx = idx - off;

	    NetNet*port = pdef->port(idx);
	    ivl_assert(*this, port->port_type() != NetNet::NOT_A_PORT);
	    if (port->port_type() == NetNet::POUTPUT)
		  continue;

	      /* A ref port is not assigned. It is bound to the variable
		 that is passed. */
	    if (port->port_type() == NetNet::PREF) {
		  if (!args[parms_idx]) {
			cerr << get_fileline() << ": error: "
			     << "Missing argument " << (idx+1)
			     << " of call to task." << endl;
			des->errors += 1;
			continue;
		  }
		  NetExpr*actual = elaborate_ref_argument(des, scope, port,
							  args[parms_idx]);
		  if (actual == 0)
			continue;

		  vector<NetExpr*> bind_args (2);
		  bind_args[0] = new NetESignal(port);
		  bind_args[1] = actual;
		  NetSTask*bind = new NetSTask("$ivl_ref_bind",
					       IVL_SFUNC_AS_TASK_IGNORE,
					       bind_args);
		  bind->set_line(*this);
		  block->append(bind);
		  continue;
	    }

	    NetAssign_*lv = new NetAssign_(port);
	    const auto lval_info = get_lval_info(lv);

	    NetExpr*rv = 0;

	    if (args[parms_idx]) {
		    // As for functions: an unpacked-array formal takes the
		    // array type as its context, not the element type.
		  ivl_type_t ctype = port->net_type();
		  if (port->unpacked_dimensions() > 0) {
			if (const netarray_t*at = port->array_type())
			      ctype = at;
		  }
		  rv = elaborate_rval_expr(des, scope, ctype,
					   args[parms_idx]);
		  if (const NetEEvent*evt = dynamic_cast<NetEEvent*> (rv)) {
			cerr << evt->get_fileline() << ": error: An event '"
			     << evt->event()->name() << "' can not be a user "
			      "task argument." << endl;
			des->errors += 1;
			continue;
		  }

	    } else if (def->port_defe(idx)) {
		  if (! gn_system_verilog()) {
			cerr << get_fileline() << ": internal error: "
			     << "Found (and using) default task expression "
			        "requires SystemVerilog." << endl;
			des->errors += 1;
		  }
		  rv = def->port_defe(idx)->dup_expr();
		  if (lval_info.type == IVL_VT_BOOL ||
		      lval_info.type == IVL_VT_LOGIC) {
			rv = pad_to_width(rv, lval_info.width, *this);
		  }

	    } else {
		  cerr << get_fileline() << ": error: "
		       << "Missing argument " << (idx+1)
		       << " of call to task." << endl;
		  des->errors += 1;
		  continue;
	    }

	    NetAssign*pr = new NetAssign(lv, rv);
	    pr->set_line(*this);
	    block->append(pr);
      }

	/* Generate the task call proper... */
      NetUTask*cur = new NetUTask(callee);
      cur->set_nonvirtual(nonvirtual);
      cur->set_line(*this);
      block->append(cur);

	/* Generate assignment statements for the output and INOUT
	   ports of the task. The l-value in this case is the
	   expression passed as a parameter, and the r-value is the
	   port to be copied out.

	   We know by definition that the r-value of this copy-out is
	   the port, which is a reg. The l-value, however, may be any
	   expression that can be a target to a procedural
	   assignment, including a memory word. */

      for (unsigned int idx = off; idx < parm_count; idx++) {

	    size_t parms_idx = idx - off;

	    NetNet*port = pdef->port(idx);

	      /* Skip input ports. */
	    ivl_assert(*this, port->port_type() != NetNet::NOT_A_PORT);
	    if (port->port_type() == NetNet::PINPUT ||
		port->port_type() == NetNet::PREF)
		  continue;


	      /* Elaborate an l-value version of the port expression
		 for output and inout ports. If the expression does
		 not exist or is not a valid l-value print an error
		 message. Note that the elaborate_lval method already
		 printed a detailed message for the latter case. */
	    NetAssign_*lv = 0;
	    if (args[parms_idx] && is_vif_member_expr(des, scope, args[parms_idx])) {
		  cerr << args[parms_idx]->get_fileline() << ": sorry: A member"
		       << " of a virtual interface cannot be passed to an output"
		       << " or inout argument of a task (" << *args[parms_idx]
		       << ")." << endl;
		  des->errors += 1;
	    } else if (args[parms_idx]) {
		  lv = args[parms_idx]->elaborate_lval(des, scope, false, false);
		  if (lv == 0) {
			cerr << args[parms_idx]->get_fileline() << ": error: "
			     << "I give up on task port " << (idx+1)
			     << " expression: " << *args[parms_idx] << endl;
		  }
	    } else if (port->port_type() == NetNet::POUTPUT) {
		    // Output ports were skipped earlier, so
		    // report the error now.
		  cerr << get_fileline() << ": error: "
		       << "Missing argument " << (idx+1)
		       << " of call to task." << endl;
		  des->errors += 1;
	    }

	    if (lv == 0)
		  continue;

	    NetExpr*rv = new NetESignal(port);

	      /* Handle any implicit cast. */
	    const auto lval_info = get_lval_info(lv);
	    if (lval_info.type != rv->expr_type()) {
		  switch (lval_info.type) {
		      case IVL_VT_REAL:
			rv = cast_to_real(rv);
			break;
		      case IVL_VT_BOOL:
			rv = cast_to_int2(rv, lval_info.width);
			break;
		      case IVL_VT_LOGIC:
			rv = cast_to_int4(rv, lval_info.width);
			break;
		      default:
			cerr << get_fileline() << ": error: "
			     << "Argument " << (idx+1) << " for task '"
			     << task->basename() << "' is called with '";
			lv->dump_lval(cerr);
			cerr << "' which has type '"
			     << lval_info.type << "'." << endl;
			cerr << get_fileline() << ":      : "
			        "The task expects to return type '"
			     << rv->expr_type() << "'." << endl;
			des->errors += 1;
			delete lv;
			delete rv;
			continue;
		  }
	    }
	    rv = pad_to_width(rv, lval_info.width, *this);

	      /* Generate the assignment statement. */
	    NetAssign*ass = new NetAssign(lv, rv, scope->is_auto() && task->is_auto());
	    ass->set_line(*this);

	    block->append(ass);
      }

        /* If this is an automatic task, generate a statement to free
           the local storage. */
      if (task->is_auto()) {
	    NetFree*fp = new NetFree(callee);
	    fp->set_line(*this);
	    block->append(fp);
      }

      return block;
}

static bool check_parm_is_const(NetExpr*param)
{
// FIXME: Are these actually needed and are others needed?
//      if (dynamic_cast<NetEConstEnum*>(param)) { cerr << "Enum" << endl; return; }
//      if (dynamic_cast<NetECString*>(param)) { cerr << "String" << endl; return; }
      if (dynamic_cast<NetEConstParam*>(param)) return true;
      if (dynamic_cast<NetECReal*>(param)) return true;
      if (dynamic_cast<NetECRealParam*>(param)) return true;
      if (dynamic_cast<NetEConst*>(param)) return true;

      return false;
}

static bool get_value_as_long(const NetExpr*expr, long&val)
{
      switch(expr->expr_type()) {
	  case IVL_VT_REAL: {
	    const NetECReal*c = dynamic_cast<const NetECReal*> (expr);
	    ivl_assert(*expr, c);
	    verireal tmp = c->value();
	    val = tmp.as_long();
	    break;
	  }

	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC: {
	    const NetEConst*c = dynamic_cast<const NetEConst*>(expr);
	    ivl_assert(*expr, c);
	    verinum tmp = c->value();
	    if (tmp.is_string()) return false;
	    val = tmp.as_long();
	    break;
	  }

	  default:
	    return false;
      }

      return true;
}

static bool get_value_as_string(const NetExpr*expr, string&str)
{
      switch(expr->expr_type()) {
	  case IVL_VT_REAL:
	    return false;
	    break;

	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC: {
	    const NetEConst*c = dynamic_cast<const NetEConst*>(expr);
	    ivl_assert(*expr, c);
	    verinum tmp = c->value();
	    if (!tmp.is_string()) return false;
	    str = tmp.as_string();
	    break;
	  }

	  default:
	    return false;
      }

      return true;
}

/* Elaborate an elaboration task. */
bool PCallTask::elaborate_elab(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);
      ivl_assert(*this, path_.size() == 1);

      unsigned parm_count = parms_.size();

      perm_string name = peek_tail_name(path_);

      if (!gn_system_verilog()) {
	    cerr << get_fileline() << ": error: Elaboration task '"
	         << name << "' requires SystemVerilog." << endl;
	    des->errors += 1;
	    return false;
      }

      if (name != "$fatal" &&
          name != "$error" &&
          name != "$warning" &&
          name != "$info") {
	    cerr << get_fileline() << ": error: '" << name
	         << "' is not a valid elaboration task." << endl;
	    des->errors += 1;
	    return true;
      }

      vector<NetExpr*>eparms (parm_count);

      bool const_parms = true;
      for (unsigned idx = 0 ;  idx < parm_count ;  idx += 1) {
	    auto &parm = parms_[idx];

	    // Elaboration tasks don't have named parameters
	    if (!parm.name.nil()) {
		  cerr << parm.get_fileline() << ": error: "
		       << "The elaboration system task `" << name
		       << "` has no argument called `" << parm.name
		       << "`." << endl;
		  des->errors++;
	    }

	    eparms[idx] = elab_sys_task_arg(des, scope, name, idx, parm.parm);
	    if (!check_parm_is_const(eparms[idx])) {
		  cerr << get_fileline() << ": error: Elaboration task "
		       << name << "() parameter [" << idx+1 << "] '"
		       << *eparms[idx] << "' is not constant." << endl;
		  des->errors += 1;
		  const_parms = false;
	    }
      }
      if (!const_parms) return true;

	// Drop the $ and convert to upper case for the severity string
      string sstr = name.str()+1;
      transform(sstr.begin(), sstr.end(), sstr.begin(), ::toupper);

      cerr << sstr << ": " << get_fileline() << ":";
      if (parm_count != 0) {
	    unsigned param_start = 0;
	      // Drop the finish number, but check it is actually valid!
	    if (name == "$fatal") {
		  long finish_num = 1;
		  if (!get_value_as_long(eparms[0],finish_num)) {
			cerr << endl;
			cerr << get_fileline() << ": error: Elaboration task "
			        "$fatal() finish number argument must be "
			        "numeric." << endl;;
			des->errors += 1;
			cerr << string(sstr.size()+1, ' ');
		  } else if ((finish_num < 0) || (finish_num > 2)) {
			cerr << endl;
			cerr << get_fileline() << ": error: Elaboration task "
			        "$fatal() finish number argument must be in "
			        "the range [0-2], given '" << finish_num
			     << "'." << endl;;
			des->errors += 1;
			cerr << string(sstr.size()+1, ' ');
		  }
		  param_start += 1;
	    }

	      // FIXME: For now just handle a single string value.
	    string str;
	    if ((parm_count == param_start + 1) && (get_value_as_string(eparms[param_start], str))) {
		  cerr << " " << str;
	    } else if (param_start < parm_count) {
		  cerr << endl;
		  cerr << get_fileline() << ": sorry: Elaboration tasks "
		          "currently only support a single string argument.";
		  des->errors += 1;
	    }
/*
	    cerr << *eparms[0];
	    for (unsigned idx = 1; idx < parm_count; idx += 1) {
	    cerr << ", " << *eparms[idx];
	    }
*/
      }
      cerr << endl;

      cerr << string(sstr.size(), ' ') << "  During elaboration  Scope: "
           << scope->fullname() << endl;

	// For a fatal mark as an error and fail elaboration.
      if (name == "$fatal") {
	    des->errors += 1;
	    return false;
      }

	// For an error just set it as an error.
      if (name == "$error") des->errors += 1;

      return true;
}

// Static properties elaborate as ordinary signals. Check every component
// of a concatenation, including nested member selections.
static bool has_class_property_(const NetAssign_*lval)
{
      for (auto part = lval; part; part = part->more)
	    for (auto cur = part; cur; cur = cur->nest())
		  if (cur->get_property_idx() >= 0)
			return true;
      return false;
}

static NetAssign_* elaborate_proc_cassign_lval_(Design*des, NetScope*scope,
					       const LineInfo&loc,
					       const PExpr*expr, bool is_force)
{
      NetAssign_*lval = expr->elaborate_lval(des, scope, !is_force, is_force);
      if (!has_class_property_(lval))
	    return lval;

      cerr << loc.get_fileline() << ": error: Non-static class properties "
	      "may not be assigned values using procedural continuous "
	      "assignments." << endl;
      des->errors += 1;
      delete_lval_list_(lval);
      return nullptr;
}

/*
 * Elaborate a procedural continuous assign. This really looks very
 * much like other procedural assignments, at this point, but there
 * is no delay to worry about. The code generator will take care of
 * the differences between continuous assign and normal assignments.
 */
NetCAssign* PCAssign::elaborate(Design*des, NetScope*scope) const
{
      NetCAssign*dev = 0;
      ivl_assert(*this, scope);

      if (scope->is_auto() && lval_->has_aa_term(des, scope)) {
	    cerr << get_fileline() << ": error: automatically allocated "
                    "variables may not be assigned values using procedural "
	            "continuous assignments." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (scope->is_auto() && expr_->has_aa_term(des, scope)) {
	    cerr << get_fileline() << ": error: automatically allocated "
                    "variables may not be referenced in procedural "
	            "continuous assignments." << endl;
	    des->errors += 1;
	    return 0;
      }

      auto lval = elaborate_proc_cassign_lval_(des, scope, *this, lval_, false);
      if (lval == 0)
	    return 0;

      if (has_darray_element_(lval)) {
	    cerr << get_fileline() << ": error: elements of dynamically "
		    "sized arrays may not be assigned values using "
		    "procedural continuous assignments." << endl;
	    des->errors += 1;
	    delete_lval_list_(lval);
	    return 0;
      }

      const auto lval_info = get_lval_info(lval);

      NetExpr*rexp = elaborate_rval_expr(des, scope, lval->net_type(),
					   lval_info.type, lval_info.width, expr_);
      if (rexp == 0)
	    return 0;

      dev = new NetCAssign(lval, rexp);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: Elaborate cassign,"
		 << " lval width=" << lval_info.width
		 << " rval width=" << rexp->expr_width()
		 << " rval=" << *rexp
		 << endl;
      }

      dev->set_line(*this);
      return dev;
}

NetDeassign* PDeassign::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      if (scope->is_auto() && lval_->has_aa_term(des, scope)) {
	    cerr << get_fileline() << ": error: automatically allocated "
                    "variables may not be assigned values using procedural "
	            "continuous assignments." << endl;
	    des->errors += 1;
	    return 0;
      }

      auto lval = elaborate_proc_cassign_lval_(des, scope, *this, lval_, false);
      if (lval == 0)
	    return 0;

      NetDeassign*dev = new NetDeassign(lval);
      dev->set_line( *this );
      return dev;
}

/*
 * Elaborate the delay statement (of the form #<expr> <statement>) as a
 * NetPDelay object. If the expression is constant, evaluate it now
 * and make a constant delay. If not, then pass an elaborated
 * expression to the constructor of NetPDelay so that the code
 * generator knows to evaluate the expression at run time.
 */
NetProc* PDelayStatement::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      if (scope->in_func()) {
	    cerr << get_fileline() << ": error: functions cannot have "
	            "delay statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (scope->in_final()) {
	    cerr << get_fileline() << ": error: final procedures cannot "
	            "have delay statements." << endl;
	    des->errors += 1;
	    return 0;
      }

	/* This call evaluates the delay expression to a NetEConst, if
	   possible. This includes transforming NetECReal values to
	   integers, and applying the proper scaling. */
      NetExpr*dex = elaborate_delay_expr(delay_, des, scope);

      NetPDelay *obj;
      if (const NetEConst*tmp = dynamic_cast<NetEConst*>(dex)) {
	    if (statement_)
		  obj = new NetPDelay(tmp->value().as_ulong64(),
		                      statement_->elaborate(des, scope));
	    else
		  obj = new NetPDelay(tmp->value().as_ulong64(), 0);

	    delete dex;

      } else {
	    if (statement_)
		  obj = new NetPDelay(dex, statement_->elaborate(des, scope));
	    else
		  obj = new NetPDelay(dex, 0);
      }
      obj->set_line(*this);
      return obj;
}

/*
 * The disable statement is not yet supported.
 */
NetProc* PDisable::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

	/* If the disable scope_ is empty then this is a SystemVerilog
	 * disable fork statement. */
      if (scope_.empty()) {
	    if (gn_system_verilog()) {
		  NetDisable*obj = new NetDisable(0);
		  obj->set_line(*this);
		  return obj;
	    } else {
		  cerr << get_fileline()
		       << ": error: 'disable fork' requires SystemVerilog."
		       << endl;
		  des->errors += 1;
		  return 0;
	    }
      }

      symbol_search_results search_results;
      if (!symbol_search(this, des, scope, scope_, lexical_pos(),
			 &search_results)) {
	    cerr << get_fileline() << ": error: Cannot find scope "
		 << scope_ << " in " << scope_path(scope) << endl;
	    des->errors += 1;
	    return 0;
      }
      if (!search_results.require_non_type(this, des,
					    "as a disable target"))
	    return nullptr;

      if (!search_results.is_scope()) {
	    cerr << get_fileline() << ": error: Cannot disable "
		 << search_results.result_type() << " `" << scope_ << "'."
		 << endl;
	    des->errors += 1;
	    return 0;
      }

      NetScope *target = search_results.scope;

      switch (target->type()) {
	  case NetScope::FUNC:
	    cerr << get_fileline() << ": error: Cannot disable functions." << endl;
	    des->errors += 1;
	    return 0;

	  case NetScope::MODULE:
	    cerr << get_fileline() << ": error: Cannot disable modules." << endl;
	    des->errors += 1;
	    return 0;

	  default:
	    break;
      }

      NetDisable*obj = new NetDisable(target);
      obj->set_line(*this);
      return obj;
}

/*
 * The do/while loop is fairly directly represented in the netlist.
 */
NetProc* PDoWhile::elaborate(Design*des, NetScope*scope) const
{
      NetExpr*ce = elab_and_eval(des, scope, cond_, -1);
      NetProc*sub;
      if (statement_)
	    sub = statement_->elaborate(des, scope);
      else
	    sub = new NetBlock(NetBlock::SEQU, 0);
      if (ce == 0 || sub == 0) {
	    delete ce;
	    delete sub;
	    return 0;
      }
      ce = condition_reduce(des, ce);
      NetDoWhile*loop = new NetDoWhile(ce, sub);
      loop->set_line(*this);
      return loop;
}

static bool check_event_select(Design*des, const name_component_t&name)
{
      if (name.index.empty()) return true;

      cerr << name.index.front().get_fileline()
	   << ": error: Cannot select from scalar event '" << name.name
	   << "'." << endl;
      des->errors += 1;
      return false;
}

/*
 * An event that is a property of a class is not a NetEvent, because
 * each object has an event of its own. It is an object that the class
 * object holds, and a trigger or an event control gets at it with an
 * expression: the class object, which may be the implied "this",
 * followed by the property.
 *
 * Test if the search turned up an event of a class, and return false
 * if not. Otherwise set either eve, for a static event, which is a
 * NetEvent in the scope of the class, or expr, the expression that
 * reads the event from its object. If the reference can not be
 * elaborated, then the error is reported and both are left nil.
 */
static bool test_class_event(Design*des, const NetScope*scope,
			     const LineInfo&loc,
			     const symbol_search_results&sr,
			     NetEvent*&eve, NetExpr*&expr)
{
      eve = nullptr;
      expr = nullptr;

      if (sr.net == nullptr || sr.path_tail.empty())
	    return false;

	// Follow the names through the class objects to the last one.
      const netclass_t*class_type = dynamic_cast<const netclass_t*>(sr.type);
      int pidx = -1;
      for (auto cur = sr.path_tail.begin() ; cur != sr.path_tail.end() ; ++ cur) {
	    if (pidx >= 0)
		  class_type = dynamic_cast<const netclass_t*>
			(class_type->get_prop_type(pidx));
	    if (class_type == nullptr)
		  return false;

	    pidx = class_type->property_idx_from_name(cur->name);
	    if (pidx < 0)
		  return false;
      }

      if (! dynamic_cast<const netevent_t*>(class_type->get_prop_type(pidx)))
	    return false;

      const name_component_t&name = sr.path_tail.back();
      if (!check_event_select(des, name))
	    return true;

      property_qualifier_t qual = class_type->get_prop_qual(pidx);
      if (const char*access = class_type->property_access_error(scope, pidx)) {
	    cerr << loc.get_fileline() << ": error: "
		 << access << " property " << name.name
		 << " is not accessible in this context."
		 << " (scope=" << scope_path(scope) << ")" << endl;
	    des->errors += 1;
	    return true;
      }

      if (qual.test_static()) {
	    eve = class_type->find_static_event(name.name);
	    ivl_assert(loc, eve);
	    return true;
      }

      if (sr.path_tail.size() > 1) {
	    cerr << loc.get_fileline() << ": sorry: "
		 << "Nested member path not yet supported for class properties."
		 << endl;
	    des->errors += 1;
	    return true;
      }

      if (sr.net->unpacked_dimensions() > 0) {
	    cerr << loc.get_fileline() << ": sorry: "
		 << "The event " << name.name << " of an object in the array "
		 << sr.net->name() << " is not supported." << endl;
	    des->errors += 1;
	    return true;
      }

      NetEProperty*tmp = new NetEProperty(sr.net, pidx, nullptr);
      tmp->set_line(loc);
      expr = tmp;
      return true;
}

/*
 * The trigger and the wait for the event of a class object are system
 * tasks, as the methods of queues are. The code generator replaces
 * them with the instructions that do the work.
 */
static NetSTask* make_class_event_task(const LineInfo&loc, const char*name,
				       NetExpr*expr)
{
      vector<NetExpr*> argv (1, expr);
      NetSTask*tmp = new NetSTask(name, IVL_SFUNC_AS_TASK_IGNORE, argv);
      tmp->set_line(loc);
      return tmp;
}

/*
 * An event statement is an event delay of some sort, attached to a
 * statement. Some Verilog examples are:
 *
 *      @(posedge CLK) $display("clock rise");
 *      @event_1 $display("event triggered.");
 *      @(data or negedge clk) $display("data or clock fall.");
 *
 * The elaborated netlist uses the NetEvent, NetEvWait and NetEvProbe
 * classes. The NetEvWait class represents the part of the netlist
 * that is executed by behavioral code. The process starts waiting on
 * the NetEvent when it executes the NetEvWait step. Net NetEvProbe
 * and NetEvTrig are structural and behavioral equivalents that
 * trigger the event, and awakens any processes blocking in the
 * associated wait.
 *
 * The basic data structure is:
 *
 *       NetEvWait ---/--->  NetEvent  <----\---- NetEvProbe
 *        ...         |                     |         ...
 *       NetEvWait ---+                     +---- NetEvProbe
 *                                          |         ...
 *                                          +---- NetEvTrig
 *
 * That is, many NetEvWait statements may wait on a single NetEvent
 * object, and Many NetEvProbe objects may trigger the NetEvent
 * object. The many NetEvWait objects pointing to the NetEvent object
 * reflects the possibility of different places in the code blocking
 * on the same named event, like so:
 *
 *         event foo;
 *           [...]
 *         always begin @foo <statement1>; @foo <statement2> end
 *
 * This tends to not happen with signal edges. The multiple probes
 * pointing to the same event reflect the possibility of many
 * expressions in the same blocking statement, like so:
 *
 *         wire reset, clk;
 *           [...]
 *         always @(reset or posedge clk) <stmt>;
 *
 * Conjunctions like this cause a NetEvent object be created to
 * represent the overall conjunction, and NetEvProbe objects for each
 * event expression.
 *
 * If the NetEvent object represents a named event from the source,
 * then there are NetEvTrig objects that represent the trigger
 * statements instead of the NetEvProbe objects representing signals.
 * For example:
 *
 *         event foo;
 *         always @foo <stmt>;
 *         initial begin
 *                [...]
 *            -> foo;
 *                [...]
 *            -> foo;
 *                [...]
 *         end
 *
 * Each trigger statement in the source generates a separate NetEvTrig
 * object in the netlist. Those trigger objects are elaborated
 * elsewhere.
 *
 * Additional complications arise when named events show up in
 * conjunctions. An example of such a case is:
 *
 *         event foo;
 *         wire bar;
 *         always @(foo or posedge bar) <stmt>;
 *
 * Since there is by definition a NetEvent object for the foo object,
 * this is handled by allowing the NetEvWait object to point to
 * multiple NetEvent objects. All the NetEvProbe based objects are
 * collected and pointed as the synthetic NetEvent object, and all the
 * named events are added into the list of NetEvent object that the
 * NetEvWait object can refer to.
 */

/*
 * A ref argument is the variable of the caller. Other processes write
 * that variable and not the argument, so an event of the argument would
 * never trigger. Report this for the cases that can be detected.
 */
static bool ref_port_in_nexus_set(const NexusSet*set)
{
      for (size_t idx = 0 ; idx < set->size() ; idx += 1) {
	    const Nexus*nex = const_cast<NexusSet*>(set)->at(idx).lnk.nexus();
	    for (const Link*cur = nex->first_nlink() ; cur ; cur = cur->next_nlink()) {
		  const NetPins*net;
		  unsigned pin;
		  cur->cur_link(net, pin);
		  const NetNet*sig = dynamic_cast<const NetNet*>(net);
		  if (sig && sig->port_type() == NetNet::PREF)
			return true;
	    }
      }
      return false;
}

/*
 * The members of a virtual interface are selected at run time, so there
 * is no nexus to wait for. All that is in the set is the handle.
 */
static bool vif_in_nexus_set(const NexusSet*set)
{
      for (size_t idx = 0 ; idx < set->size() ; idx += 1) {
	    Nexus*nex = const_cast<NexusSet*>(set)->at(idx).lnk.nexus();
	    const NetNet*sig = nex->pick_any_net();
	    if (sig && dynamic_cast<const netvirtual_interface_t*>(sig->net_type()))
		  return true;
      }
      return false;
}

static void sorry_ref_port_event(Design*des, const LineInfo&loc)
{
      cerr << loc.get_fileline() << ": sorry: "
	   << "Events on a ref argument are not supported yet." << endl;
      des->errors += 1;
}

/*
 * An event expression with an iff qualifier (IEEE 1800 9.4.2.3) only
 * matches when its condition is true:
 *
 *     @(<event> iff <cond>) <statement>
 *
 * becomes
 *
 *     begin
 *         do @(<event>);
 *         while (1 !== <cond>);
 *         <statement>;
 *     end
 *
 * When the event statement is the whole body of an always process, the
 * process loop already repeats the wait, so this becomes the simpler
 * form below, which is also accepted as the body of an always_ff:
 *
 *     @(<event>) if (<cond>) <statement>;
 */
NetProc* PEventStatement::elaborate_st(Design*des, NetScope*scope,
				       NetProc*enet, bool in_process_loop) const
{
      if (!has_iff())
	    return elaborate_events_(des, scope, enet);

      if (expr_.size() != 1) {
	    cerr << get_fileline() << ": sorry: An iff qualifier in a list"
	            " of events is not currently supported." << endl;
	    des->errors += 1;
	    delete enet;
	    return 0;
      }

      PExpr*pe = expr_[0]->iff();
      NetExpr*cond = elab_and_eval(des, scope, pe, -1);
      if (cond == 0) {
	    cerr << pe->get_fileline() << ": error: Unable to elaborate"
	            " iff condition expression." << endl;
	    des->errors += 1;
	    delete enet;
	    return 0;
      }
      cond = condition_reduce(des, cond);

      if (in_process_loop) {
	    ivl_assert(*this, enet);
	    NetCondit*cst = new NetCondit(cond, enet, 0);
	    cst->set_line(*pe);
	    return elaborate_events_(des, scope, cst);
      }

      cond = new NetEBComp('N', cond, new NetEConst(verinum(verinum::V1)));
      cond->set_line(*pe);
      eval_expr(cond);

      NetProc*wait = elaborate_events_(des, scope, 0);
      if (wait == 0) {
	    delete cond;
	    delete enet;
	    return 0;
      }
      NetDoWhile*loop = new NetDoWhile(cond, wait);
      loop->set_line(*this);

      if (enet == 0)
	    return loop;

      NetBlock*block = new NetBlock(NetBlock::SEQU, 0);
      block->set_line(*this);
      block->append(loop);
      block->append(enet);
      return block;
}

NetProc* PEventStatement::elaborate_events_(Design*des, NetScope*scope,
					    NetProc*enet) const
{
      ivl_assert(*this, scope);

      if (scope->in_func()) {
	    cerr << get_fileline() << ": error: functions cannot have "
	            "event statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (scope->in_final()) {
	    cerr << get_fileline() << ": error: final procedures cannot "
	            "have event statements." << endl;
	    des->errors += 1;
	    return 0;
      }

	/* The events of members of interfaces that are accessed through
	   virtual interfaces are selected by the handles at run time. A
	   list of them is passed to the code generator as a call of an
	   internal task with the handle, the member name and the edge
	   (the PEEvent::edge_t) of each event. */
      vector<NetExpr*> vif_argv;
      unsigned vif_count = 0;
      bool vif_errors = false;
      for (const PEEvent*cur : expr_) {
	    const PEIdent*ident = dynamic_cast<const PEIdent*>(cur->expr());
	    NetExpr*handle;
	    NetNet*member;
	    NetEvent*ev;
	    if (!ident || !ident->elaborate_vif_member(des, scope, handle,
						       member, &ev))
		  continue;
	    vif_count += 1;
	    if (!handle) {
		  vif_errors = true;
		  continue;
	    }
	    if (!ident->path().back().index.empty()) {
		  cerr << get_fileline() << ": sorry: An event on a select of"
		       << " a member of a virtual interface is not supported ("
		       << ident->path() << ")." << endl;
		  des->errors += 1;
		  vif_errors = true;
	    } else if (ev && cur->type() != PEEvent::ANYEDGE) {
		  cerr << get_fileline() << ": error: An edge cannot be used"
		       << " with a named event (" << ident->path() << ")."
		       << endl;
		  des->errors += 1;
		  vif_errors = true;
	    } else if (member && cur->type() != PEEvent::ANYEDGE &&
		       (member->data_type() == IVL_VT_REAL ||
			member->data_type() == IVL_VT_STRING)) {
		  cerr << get_fileline() << ": error: An edge cannot be"
		       << " used with a real or string member of a virtual"
		       << " interface (" << ident->path() << ")." << endl;
		  des->errors += 1;
		  vif_errors = true;
	    }
	    if (!ev && !member) {
		  cerr << get_fileline() << ": internal error: No event or "
		          "member found for virtual interface ("
		       << ident->path() << ")." << endl;
		  des->errors += 1;
		  vif_errors = true;
		  continue;
	    }
	    perm_string name = ev ? ev->name() : member->name();
	    vif_argv.push_back(handle);
	    vif_argv.push_back(new NetEConst(verinum(name.str())));
	    vif_argv.push_back(new NetEConst(verinum((uint64_t)cur->type(), 32)));
      }

      if (vif_count) {
	    if (vif_count != expr_.size()) {
		  cerr << get_fileline() << ": sorry: A list of events that"
		       << " has members of virtual interfaces and other events"
		       << " is not supported." << endl;
		  des->errors += 1;
		  vif_errors = true;
	    }
	    if (vif_errors) {
		  for (NetExpr*cur : vif_argv)
			delete cur;
		  delete enet;
		  return 0;
	    }

	    NetSTask*sys = new NetSTask("$ivl_vif$wait",
					IVL_SFUNC_AS_TASK_IGNORE, vif_argv);
	    sys->set_line(*this);
	    NetBlock*blk = new NetBlock(NetBlock::SEQU, 0);
	    blk->set_line(*this);
	    blk->append(sys);
	    if (enet)
		  blk->append(enet);
	    return blk;
      }

	/* The event of a class object is not a NetEvent. The wait for
	   it is a statement of its own, that goes in front of the
	   statement that the event control guards. */

      for (unsigned idx = 0 ;  idx < expr_.size() ;  idx += 1) {
	    const PEIdent*id = dynamic_cast<PEIdent*>(expr_[idx]->expr());
	    if (id == 0)
		  continue;

	    symbol_search_results sr;
	    symbol_search(this, des, scope, id->path(), id->lexical_pos(), &sr);

	    NetEvent*eve;
	    NetExpr*obj_event;
	    if (!test_class_event(des, scope, *this, sr, eve, obj_event))
		  continue;

	      // A static event is a named event, and is handled below.
	    if (eve)
		  continue;

	    if (obj_event == 0)
		  return 0;

	    if (expr_[idx]->type() != PEEvent::ANYEDGE) {
		  cerr << get_fileline() << ": error: An edge can not be "
			"used with a named event ("
		       << id->path().back().name << ")." << endl;
		  des->errors += 1;
		  delete obj_event;
		  return 0;
	    }

	    if (expr_.size() > 1) {
		  cerr << get_fileline() << ": sorry: The event of a class "
			"object (" << id->path() << ") is not supported in "
			"a list of events." << endl;
		  des->errors += 1;
		  delete obj_event;
		  return 0;
	    }

	    NetBlock*blk = new NetBlock(NetBlock::SEQU, 0);
	    blk->set_line(*this);
	    blk->append(make_class_event_task(*this, "$ivl_class_event$wait",
					      obj_event));
	    if (enet)
		  blk->append(enet);
	    return blk;
      }

	/* Create a single NetEvent and NetEvWait. Then, create a
	   NetEvProbe for each conjunctive event in the event
	   list. The NetEvProbe objects all refer back to the NetEvent
	   object. */

      NetEvent*ev = new NetEvent(scope->local_symbol());
      ev->set_line(*this);
      ev->local_flag(true);
      unsigned expr_count = 0;

      NetEvWait*wa = new NetEvWait(enet);
      wa->set_line(*this);

	/* If there are no expressions, this is a signal that it is an
	   @* statement. Generate an expression to use. */

      if (expr_.size() == 0) {
	    ivl_assert(*this, enet);
	     /* For synthesis or always_comb/latch we want just the inputs,
	      * but for the rest we want inputs and outputs that may cause
	      * a value to change. */
	    extern bool synthesis; /* Synthesis flag from main.cc */
	    bool rem_out = false;
	    if (synthesis || always_sens_) {
		  rem_out = true;
	    }
	      // If this is an always_comb/latch then we need an implicit T0
	      // trigger of the event expression.
	    if (always_sens_) wa->set_t0_trigger();
	    NexusSet*nset = enet->nex_input(rem_out, always_sens_);
	    if (nset == 0) {
		  cerr << get_fileline() << ": error: Unable to elaborate:"
		       << endl;
		  enet->dump(cerr, 6);
		  des->errors += 1;
		  return enet;
	    }
	    if (ref_port_in_nexus_set(nset))
		  sorry_ref_port_event(des, *this);
	    if (vif_in_nexus_set(nset)) {
		  cerr << get_fileline() << ": sorry: An implicit event control"
		       << " that uses a virtual interface is not supported." << endl;
		  des->errors += 1;
	    }

	    if (nset->size() == 0) {
                  if (always_sens_) return wa;

		  cerr << get_fileline() << ": warning: @* found no "
		          "sensitivities so it will never trigger."
		       << endl;
		    /* Add the currently unreferenced event to the scope. */
		  scope->add_event(ev);
		    /* Delete the current wait, create a new one with no
		     * statement and add the event to it. This creates a
		     * perpetual wait since nothing will ever trigger the
		     * unreferenced event. */
		  delete wa;
		  wa = new NetEvWait(0);
		  wa->set_line(*this);
		  wa->add_event(ev);
		  return wa;
	    }

	    NetEvProbe*pr = new NetEvProbe(scope, scope->local_symbol(),
					   ev, NetEvProbe::ANYEDGE,
					   nset->size());
	    for (unsigned idx = 0 ;  idx < nset->size() ;  idx += 1) {
		  unsigned wid = nset->at(idx).wid;
		  unsigned vwid = nset->at(idx).lnk.nexus()->vector_width();
		    // Is this a part select?
		  if (always_sens_ && (wid != vwid)) {
			// A static write to another slice of this vector
			// must not wake the process.
			Nexus*nex = nset->at(idx).lnk.nexus();
			  // NetPartSelect connects to pin zero. An alias
			  // on this nexus may be a different array word.
			NetNet*sig = nullptr;
			for (Link*lnk = nex->first_nlink() ; lnk ; lnk = lnk->next_nlink()) {
			      sig = dynamic_cast<NetNet*>(lnk->get_obj());
			      if (sig && sig->pin_count() == 1) break;
			}
			ivl_assert(*this, sig && sig->pin_count() == 1);
			unsigned base = nset->at(idx).base;
			ivl_assert(*this, wid && base < vwid && wid <= vwid-base);
			NetPartSelect*part = new NetPartSelect(sig, base, wid,
							       NetPartSelect::VP);
			part->set_line(*this);
			des->add_node(part);
			auto vec = new netvector_t(sig->data_type(), wid-1, 0);
			NetNet*tmp = new NetNet(scope, scope->local_symbol(),
						NetNet::IMPLICIT, vec);
			tmp->local_flag(true);
			tmp->set_line(*this);
			connect(tmp->pin(0), part->pin(0));
			connect(tmp->pin(0), pr->pin(idx));
		  } else {
			connect(nset->at(idx).lnk, pr->pin(idx));
		  }
	    }

	    delete nset;
	    des->add_node(pr);

	    expr_count = 1;

      } else for (unsigned idx = 0 ;  idx < expr_.size() ;  idx += 1) {

	    ivl_assert(*this, expr_[idx]->expr());

	      /* If the expression is an identifier that matches a
		 named event, then handle this case all at once and
		 skip the rest of the expression handling. */

	    if (const PEIdent*id = dynamic_cast<PEIdent*>(expr_[idx]->expr())) {
		  symbol_search_results sr;
		  symbol_search(this, des, scope, id->path(), id->lexical_pos(), &sr);

		    /* The named event may be a static event of a
		       class, that is found through an object. */
		  NetEvent*eve = sr.scope ? sr.eve : 0;
		  NetExpr*obj_event = 0;
		  if (eve == 0)
			test_class_event(des, scope, *this, sr, eve, obj_event);
		  ivl_assert(*this, obj_event == 0);

		  if (eve) {
			if (!check_event_select(des, id->path().back())) continue;
			wa->add_event(eve);
			  /* You can not look for the posedge or negedge of
			   * an event. */
			if (expr_[idx]->type() != PEEvent::ANYEDGE) {
                              cerr << get_fileline() << ": error: ";
                              switch (expr_[idx]->type()) {
				  case PEEvent::POSEDGE:
				    cerr << "posedge";
				    break;
				  case PEEvent::NEGEDGE:
				    cerr << "negedge";
				    break;
				  case PEEvent::EDGE:
				    cerr << "edge";
				    break;
				  default:
				    cerr << "unknown edge type!";
				    ivl_assert(*this, 0);
			      }
			      cerr << " can not be used with a named event ("
			           << eve->name() << ")." << endl;
                              des->errors += 1;
			}
			continue;
		  }
	    }


	      /* So now we have a normal event expression. Elaborate
		 the sub-expression as a net and decide how to handle
		 the edge. */

            if (scope->is_auto()) {
                  if (! dynamic_cast<PEIdent*>(expr_[idx]->expr())) {
                        cerr << get_fileline() << ": sorry, complex event "
                                "expressions are not yet supported in "
                                "automatic tasks." << endl;
                        des->errors += 1;
                        return 0;
                  }
            }

	      // An event expression that reads members through virtual
	      // interfaces would need to be evaluated at run time.
	    std::vector<NetESFunc*> vif_loads;
	    PEIdent::vif_loads = &vif_loads;
	    NetExpr*tmp = elab_and_eval(des, scope, expr_[idx]->expr(), -1);
	    PEIdent::vif_loads = nullptr;
	    if (tmp && !vif_loads.empty()) {
		  cerr << get_fileline() << ": sorry: An event expression that"
		       << " reads members of virtual interfaces is not supported ("
		       << *expr_[idx]->expr() << ")." << endl;
		  des->errors += 1;
		  delete tmp;
		  continue;
	    }
	    if (tmp == 0) {
		  cerr << get_fileline() << ": error: "
			  "Failed to evaluate event expression '"
		       << *expr_[idx] << "'." << endl;
		  des->errors += 1;
		  continue;
	    }

	      // posedge, negedge and edge are not allowed on real expressions.
	    if ((tmp->expr_type() == IVL_VT_REAL) &&
	        (expr_[idx]->type() != PEEvent::ANYEDGE)) {
		  cerr << get_fileline() << ": error: '";
		  switch (expr_[idx]->type()) {
		    case PEEvent::POSEDGE:
			cerr << "posedge";
			break;
		    case PEEvent::NEGEDGE:
			cerr << "negedge";
			break;
		    case PEEvent::EDGE:
			cerr << "edge";
			break;
		    default:
			ivl_assert(*this, 0);
		  }
		  cerr << "' cannot be used with real expressions '"
		       << *expr_[idx]->expr() << "'." << endl;
		  des->errors += 1;
		  continue;
	    }

	      // A string variable can be waited on directly. Synthesis
	      // does not accept strings, since the net functors cannot
	      // process them.
	    NetNet*expr = 0;
	    NetESignal*str_sig = dynamic_cast<NetESignal*>(tmp);
	    if (str_sig && str_sig->expr_type() == IVL_VT_STRING
		&& str_sig->word_index() == 0)
		  expr = str_sig->sig();
	    else
		  expr = tmp->synthesize(des, scope, tmp);
	    if (expr == 0) {
		  expr_[idx]->dump(cerr);
		  cerr << endl;
		  des->errors += 1;
		  continue;
	    }
	    ivl_assert(*this, expr);

	    if (expr->port_type() == NetNet::PREF)
		  sorry_ref_port_event(des, *this);

	    delete tmp;

	    unsigned pins = (expr_[idx]->type() == PEEvent::ANYEDGE)
		  ? expr->pin_count() : 1;

	    NetEvProbe*pr;
	    switch (expr_[idx]->type()) {
		case PEEvent::POSEDGE:
		  pr = new NetEvProbe(scope, scope->local_symbol(), ev,
				      NetEvProbe::POSEDGE, pins);
		  break;

		case PEEvent::NEGEDGE:
		  pr = new NetEvProbe(scope, scope->local_symbol(), ev,
				      NetEvProbe::NEGEDGE, pins);
		  break;

		case PEEvent::EDGE:
		  pr = new NetEvProbe(scope, scope->local_symbol(), ev,
				      NetEvProbe::EDGE, pins);
		  break;

		case PEEvent::ANYEDGE:
		  pr = new NetEvProbe(scope, scope->local_symbol(), ev,
				      NetEvProbe::ANYEDGE, pins);
		  break;

		default:
		  pr = NULL;
		  ivl_assert(*this, 0);
	    }

	    for (unsigned p = 0 ;  p < pr->pin_count() ; p += 1)
		  connect(pr->pin(p), expr->pin(p));

	    des->add_node(pr);
	    expr_count += 1;
      }

	/* If there was at least one conjunction that was an
	   expression (and not a named event) then add this
	   event. Otherwise, we didn't use it so delete it. */
      if (expr_count > 0) {
	    scope->add_event(ev);
	    wa->add_event(ev);
	      /* NOTE: This event that I am adding to the wait may be
		 a duplicate of another event somewhere else. However,
		 I don't know that until all the modules are hooked
		 up, so it is best to leave find_similar_event to
		 after elaboration. */
      } else {
	    delete ev;
      }

      return wa;
}

/*
 * This is the special case of the event statement, the wait
 * statement. This is elaborated into a slightly more complicated
 * statement that uses non-wait statements:
 *
 *     wait (<expr>)  <statement>
 *
 * becomes
 *
 *     begin
 *         while (1 !== <expr>)
 *           @(<expr inputs>) <noop>;
 *         <statement>;
 *     end
 */
NetProc* PEventStatement::elaborate_wait(Design*des, NetScope*scope,
					 NetProc*enet) const
{
      ivl_assert(*this, scope);
      ivl_assert(*this, expr_.size() == 1);

      if (scope->in_func()) {
	    cerr << get_fileline() << ": error: functions cannot have "
	            "wait statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (scope->in_final()) {
	    cerr << get_fileline() << ": error: final procedures cannot "
	            "have wait statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      PExpr *pe = expr_[0]->expr();

	/* Elaborate the wait expression. Evaluate it after reducing
	   it to its logical value. */

      PExpr::width_mode_t mode = PExpr::SIZED;
      pe->test_width(des, scope, mode);
      std::vector<NetESFunc*> vif_loads;
      PEIdent::vif_loads = &vif_loads;
      NetExpr*expr = pe->elaborate_expr(des, scope, pe->expr_width(),
                                        PExpr::NO_FLAGS);
      PEIdent::vif_loads = nullptr;
      if (expr == 0) {
	    cerr << get_fileline() << ": error: Unable to elaborate"
		  " wait condition expression." << endl;
	    des->errors += 1;
	    return 0;
      }

      expr = condition_reduce(des, expr);

	/* precalculate as much as possible of the wait expression. */
      eval_expr(expr);

	/* Detect the unusual case that the wait expression is
	   constant. Constant true is OK (it becomes transparent) but
	   constant false is almost certainly not what is intended. */
      ivl_assert(*this, expr->expr_width() == 1);
      if (const NetEConst*ce = dynamic_cast<NetEConst*>(expr)) {
	    verinum val = ce->value();
	    ivl_assert(*this, val.len() == 1);

	      /* Constant true -- wait(1) <s1> reduces to <s1>. */
	    if (val[0] == verinum::V1) {
		  delete expr;
		  ivl_assert(*this, enet);
		  return enet;
	    }

	      /* Otherwise, false. wait(0) blocks permanently. */

	    cerr << get_fileline() << ": warning: wait expression is "
		 << "constant false." << endl;
	    cerr << get_fileline() << ":        : The statement will "
		 << "block permanently." << endl;

	      /* Create an event wait and an otherwise unreferenced
		 event variable to force a perpetual wait. */
	    NetEvent*wait_event = new NetEvent(scope->local_symbol());
	    wait_event->set_line(*this);
	    wait_event->local_flag(true);
	    scope->add_event(wait_event);

	    NetEvWait*wait = new NetEvWait(0);
	    wait->add_event(wait_event);
	    wait->set_line(*this);

	    delete expr;
	    delete enet;
	    return wait;
      }

	/* Invert the sense of the test with an exclusive NOR. In
	   other words, if this adjusted expression returns TRUE, then
	   wait. */
      ivl_assert(*this, expr->expr_width() == 1);
      expr = new NetEBComp('N', expr, new NetEConst(verinum(verinum::V1)));
      expr->set_line(*pe);
      eval_expr(expr);

	/* The members that are read through virtual interfaces are selected
	   by the handles at run time, so the loop waits for a change of any
	   of them, and then tests the condition again. */
      if (!vif_loads.empty()) {
	    NexusSet*nset = expr->nex_input();
	    bool mixed = false;
	    for (size_t idx = 0 ; nset && idx < nset->size() ; idx += 1) {
		  const NetNet*sig = nset->at(idx).lnk.nexus()->pick_any_net();
		  if (!sig || sig->data_type() != IVL_VT_CLASS)
			mixed = true;
	    }
	    delete nset;
	    if (mixed) {
		  cerr << get_fileline() << ": sorry: A wait condition that reads"
		       << " members of virtual interfaces and other variables is"
		       << " not supported." << endl;
		  des->errors += 1;
		  delete expr;
		  delete enet;
		  return 0;
	    }

	    vector<NetExpr*> argv;
	    for (const NetESFunc*load : vif_loads) {
		  argv.push_back(load->parm(0)->dup_expr());
		  argv.push_back(load->parm(1)->dup_expr());
		  argv.push_back(new NetEConst(verinum((uint64_t)PEEvent::ANYEDGE, 32)));
	    }
	    NetSTask*sys = new NetSTask("$ivl_vif$wait", IVL_SFUNC_AS_TASK_IGNORE, argv);
	    sys->set_line(*this);
	    NetWhile*loop = new NetWhile(expr, sys);
	    loop->set_line(*this);
	    if (enet == 0)
		  return loop;

	    NetBlock*block = new NetBlock(NetBlock::SEQU, 0);
	    block->append(loop);
	    block->append(enet);
	    block->set_line(*this);
	    return block;
      }

      NetEvent*wait_event = new NetEvent(scope->local_symbol());
      wait_event->set_line(*this);
      wait_event->local_flag(true);
      scope->add_event(wait_event);

      NetEvWait*wait = new NetEvWait(0 /* noop */);
      wait->add_event(wait_event);
      wait->set_line(*this);

      NexusSet*wait_set = expr->nex_input();
      if (wait_set == 0) {
	    cerr << get_fileline() << ": internal error: No NexusSet"
		 << " from wait expression." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (wait_set->size() == 0) {
	    cerr << get_fileline() << ": internal error: Empty NexusSet"
		 << " from wait expression." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (ref_port_in_nexus_set(wait_set))
	    sorry_ref_port_event(des, *this);

      NetEvProbe*wait_pr = new NetEvProbe(scope, scope->local_symbol(),
					  wait_event, NetEvProbe::ANYEDGE,
					  wait_set->size());
      for (unsigned idx = 0; idx < wait_set->size() ;  idx += 1)
	    connect(wait_set->at(idx).lnk, wait_pr->pin(idx));

      delete wait_set;
      des->add_node(wait_pr);

      NetWhile*loop = new NetWhile(expr, wait);
      loop->set_line(*this);

	/* If there is no real substatement (i.e., "wait (foo) ;") then
	   we are done. */
      if (enet == 0)
	    return loop;

	/* Create a sequential block to combine the wait loop and the
	   delayed statement. */
      NetBlock*block = new NetBlock(NetBlock::SEQU, 0);
      block->append(loop);
      block->append(enet);
      block->set_line(*this);

      return block;
}

/*
 * This is a special case of the event statement, the wait fork
 * statement. This is elaborated into a simplified statement.
 *
 *     wait fork;
 *
 * becomes
 *
 *     @(0) <noop>;
 */
NetProc* PEventStatement::elaborate_wait_fork(Design*des, const NetScope*scope) const
{
      ivl_assert(*this, scope);
      ivl_assert(*this, expr_.size() == 1);
      ivl_assert(*this, expr_[0] == 0);
      ivl_assert(*this, ! statement_);

      if (scope->in_func()) {
	    cerr << get_fileline() << ": error: functions cannot have "
	            "wait fork statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (scope->in_final()) {
	    cerr << get_fileline() << ": error: final procedures cannot "
	            "have wait fork statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (gn_system_verilog()) {
	    NetEvWait*wait = new NetEvWait(0 /* noop */);
	    wait->add_event(0);
	    wait->set_line(*this);
	    return wait;
      } else {
	    cerr << get_fileline()
	         << ": error: 'wait fork' requires SystemVerilog." << endl;
	    des->errors += 1;
	    return 0;
      }

}

NetProc* PEventStatement::elaborate(Design*des, NetScope*scope) const
{
      return elaborate_(des, scope, false);
}

NetProc* PEventStatement::elaborate_process(Design*des, NetScope*scope) const
{
      return elaborate_(des, scope, true);
}

NetProc* PEventStatement::elaborate_(Design*des, NetScope*scope,
				     bool in_process_loop) const
{
	/* Check to see if this is a wait fork statement. */
      if ((expr_.size() == 1) && (expr_[0] == 0))
		  return elaborate_wait_fork(des, scope);

      NetProc*enet = 0;
      if (statement_) {
	    enet = statement_->elaborate(des, scope);
	    if (enet == 0)
		  return 0;

      } else {
	    enet = new NetBlock(NetBlock::SEQU, 0);
	    enet->set_line(*this);
      }

      if ((expr_.size() == 1) && (expr_[0]->type() == PEEvent::POSITIVE))
	    return elaborate_wait(des, scope, enet);

      return elaborate_st(des, scope, enet, in_process_loop);
}

/*
 * Forever statements are represented directly in the netlist. It is
 * theoretically possible to use a while structure with a constant
 * expression to represent the loop, but why complicate the code
 * generators so?
 */
NetProc* PForever::elaborate(Design*des, NetScope*scope) const
{
      NetProc*stat;
      if (statement_)
	    stat = statement_->elaborate(des, scope);
      else
	    stat = new NetBlock(NetBlock::SEQU, 0);
      if (stat == 0) return 0;

      NetForever*proc = new NetForever(stat);
      proc->set_line(*this);
      return proc;
}

/*
 * Force is like a procedural assignment, most notably procedural
 * continuous assignment:
 *
 *    force <lval> = <rval>
 *
 * The <lval> can be anything that a normal behavioral assignment can
 * take, plus net signals. This is a little bit more lax than the
 * other procedural assignments.
 */
NetForce* PForce::elaborate(Design*des, NetScope*scope) const
{
      NetForce*dev = 0;
      ivl_assert(*this, scope);

      if (scope->is_auto() && lval_->has_aa_term(des, scope)) {
	    cerr << get_fileline() << ": error: automatically allocated "
                    "variables may not be assigned values using procedural "
	            "force statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (scope->is_auto() && expr_->has_aa_term(des, scope)) {
	    cerr << get_fileline() << ": error: automatically allocated "
                    "variables may not be referenced in procedural force "
	            "statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      auto lval = elaborate_proc_cassign_lval_(des, scope, *this, lval_, true);
      if (lval == 0)
	    return 0;

      if (has_darray_element_(lval)) {
	    cerr << get_fileline() << ": error: elements of dynamically "
		    "sized arrays may not be assigned values using "
		    "procedural force statements." << endl;
	    des->errors += 1;
	    delete_lval_list_(lval);
	    return 0;
      }

      const auto lval_info = get_lval_info(lval);

	// Like a variety of other assigns, we need to figure out a
	// better way to get a reasonable lv_net_type value, and that
	// probably will involve NetAssign_ having a method for
	// synthesizing one as needed.
      NetExpr*rexp = elaborate_rval_expr(des, scope, lval->net_type(),
					   lval_info.type, lval_info.width, expr_);
      if (rexp == 0)
	    return 0;

      dev = new NetForce(lval, rexp);

      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: Elaborate force,"
		 << " lval width=" << lval->lwidth()
		 << " rval width=" << rexp->expr_width()
		 << " rval=" << *rexp
		 << endl;
      }

      dev->set_line(*this);
      return dev;
}

/*
 * The foreach statement can be written as a for statement like so:
 *
 *     for (<idx> = $left(<array>) ; <idx> {<,>}= $right(<array>) ; <idx> {+,-}= 1)
 *          <statement_>
 *
 * The <idx> variable is already known to be in the containing named
 * block scope, which was created by the parser.
 */
NetProc* PForeach::elaborate(Design*des, NetScope*scope) const
{
      auto array_scope = scope->parent();
      ivl_assert(*this, array_scope);

      auto array_expr = array_var_->elaborate_variable(des, array_scope);
      if (!array_expr) return nullptr;

      ivl_type_t array_type = array_expr->net_type();
      if (!array_type) {
	    cerr << get_fileline() << ": error: I can't handle the type of "
		 << *array_var_ << " as a foreach loop." << endl;
	    des->errors += 1;
	    return nullptr;
      }

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PForeach::elaborate: "
		 << "Scan array " << *array_var_ << " of type "
		 << *array_type << "." << endl;
      }

      if (auto assoc = dynamic_cast<const netassoc_t*>(array_type))
	    return elaborate_assoc_(des, scope, assoc, array_expr.release());

      netranges_t dims;
      ivl_type_t element_type = array_type;
      while (auto unpacked = dynamic_cast<const netuarray_t*>(element_type)) {
	    const netranges_t&unpacked_dims = unpacked->static_dimensions();
	    dims.insert(dims.end(), unpacked_dims.begin(), unpacked_dims.end());
	    element_type = unpacked->element_type();
      }

      netranges_t packed_dims = element_type->slice_dimensions();
      dims.insert(dims.end(), packed_dims.begin(), packed_dims.end());

      const bool dynamic_array = dynamic_cast<const netdarray_t*>(array_type)
	    || (dims.empty() && array_type->base_type() == IVL_VT_STRING);
      if (!dynamic_array)
	    return elaborate_static_array_(des, scope, dims);

	// At this point, we know that the array is dynamic so we
	// handle that slightly differently, using run-time tests.

      if (index_vars_.size() != 1) {
	    cerr << get_fileline() << ": sorry: "
		 << "Multi-index foreach loops not supported." << endl;
	    des->errors += 1;
      }

	// Get the signal for the index variable.
      pform_name_t index_name;
      index_name.push_back(name_component_t(index_vars_[0]));
      NetNet*idx_sig = des->find_signal(scope, index_name);
      ivl_assert(*this, idx_sig);

      NetESignal*idx_exp = new NetESignal(idx_sig);
      idx_exp->set_line(*this);

      NetExpr*init_expr;
      NetEBComp*cond_expr;
      if (array_type->base_type() == IVL_VT_STRING) {
	      // The characters of a string are numbered from 0, and $low and
	      // $high do not accept a string: for (idx = 0 ; idx < len ; ...)
	    init_expr = make_const_val_s(0);

	    NetESFunc*len_exp = new NetESFunc("$ivl_string_method$len",
					      &netvector_t::atom2s32, 1);
	    len_exp->set_line(*this);
	    len_exp->parm(0, array_expr.release());

	    cond_expr = new NetEBComp('<', idx_exp, len_exp);
      } else {
	      // This is a dynamic array or queue where $low is $left and $high
	      // is $right. It will always count up.

	      // Make an initialization expression for the index.
	    NetESFunc*low_exp = new NetESFunc("$low", &netvector_t::atom2s32, 1);
	    low_exp->parm(0, array_expr->dup_expr());
	    init_expr = low_exp;

	      // Make a condition expression: idx <= $high(array)
	    NetESFunc*high_exp = new NetESFunc("$high", &netvector_t::atom2s32, 1);
	    high_exp->set_line(*this);
	    high_exp->parm(0, array_expr.release());

	    cond_expr = new NetEBComp('L', idx_exp, high_exp);
      }
      init_expr->set_line(*this);
      cond_expr->set_line(*this);

	/* Elaborate the statement that is contained in the foreach
	   loop. */
      NetProc*sub;
      if (statement_)
	    sub = statement_->elaborate(des, scope);
      else
	    sub = new NetBlock(NetBlock::SEQU, 0);

	/* Make a step statement: idx += 1 */
      NetAssign_*idx_lv = new NetAssign_(idx_sig);
      NetEConst*step_val = make_const_val(1);
      NetAssign*step = new NetAssign(idx_lv, '+', step_val);
      step->set_line(*this);

      NetForLoop*stmt = new NetForLoop(idx_sig, init_expr, cond_expr, sub, step);
      stmt->set_line(*this);

      return stmt;
}

/*
 * A foreach loop over an associative array walks its keys in order
 * (IEEE1800-2017 7.8.2 and 12.7.3):
 *
 *     if (a.first(k)) do <statement> while (a.next(k));
 *
 * The index variable was declared as an int; it gets the index type of
 * the array instead. A wildcard index type is not allowed (7.8.1).
 */
NetProc* PForeach::elaborate_assoc_(Design*des, NetScope*scope,
				    const netassoc_t*assoc,
				    NetExpr*array_expr) const
{
      if (index_vars_.size() != 1) {
	    cerr << get_fileline() << ": sorry: "
		 << "Multi-index foreach loops are not supported for "
		 << "associative arrays." << endl;
	    des->errors += 1;
	    delete array_expr;
	    return nullptr;
      }

      if (assoc->wildcard()) {
	    cerr << get_fileline() << ": error: An associative array with "
		 << "a wildcard index type cannot be used in a foreach loop."
		 << endl;
	    des->errors += 1;
	    delete array_expr;
	    return nullptr;
      }

      pform_name_t index_name;
      index_name.push_back(name_component_t(index_vars_[0]));
      NetNet*idx_sig = des->find_signal(scope, index_name);
      ivl_assert(*this, idx_sig);

      perm_string idx_name = idx_sig->name();
      LineInfo idx_where = *idx_sig;
      delete idx_sig;
      idx_sig = new NetNet(scope, idx_name, NetNet::REG, assoc->key_type());
      idx_sig->set_line(idx_where);

      auto make_step = [&](const char*name) {
	    NetESFunc*fun = new NetESFunc(name, &netvector_t::atom2s32, 2);
	    fun->set_line(*this);
	    fun->parm(0, array_expr->dup_expr());
	    NetESignal*key = new NetESignal(idx_sig);
	    key->set_line(*this);
	    fun->parm(1, key);
	    return fun;
      };

      NetProc*sub;
      if (statement_)
	    sub = statement_->elaborate(des, scope);
      else
	    sub = new NetBlock(NetBlock::SEQU, 0);

      NetDoWhile*loop = new NetDoWhile(make_step("$ivl_assoc_method$next"), sub);
      loop->set_line(*this);
      NetCondit*stmt = new NetCondit(make_step("$ivl_assoc_method$first"),
				     loop, nullptr);
      stmt->set_line(*this);
      delete array_expr;
      return stmt;
}

/*
 * This is a variant of the PForeach::elaborate() method that handles
 * the case that the array has static dimensions. We can use constants
 * and possibly do some optimizations.
 */
NetProc* PForeach::elaborate_static_array_(Design*des, NetScope*scope,
					   const netranges_t&dims) const
{
      if (debug_elaborate) {
	    cerr << get_fileline() << ": PForeach::elaborate_static_array_: "
		 << "Handle as array with static dimensions." << endl;
      }

      NetProc*sub;
      if (statement_)
	    sub = statement_->elaborate(des, scope);
      else
	    sub = new NetBlock(NetBlock::SEQU, 0);
      NetForLoop*stmt = 0;

      if (index_vars_.size() > dims.size()) {
	    delete sub;
	    cerr << get_fileline() << ": error: Number of foreach loop variables"
	         << "(" << index_vars_.size() << ") must not exceed number of "
		 << "array dimensions (" << dims.size() << ")." << endl;
	    des->errors++;
	    return nullptr;
      }

      for (int idx_idx = index_vars_.size()-1 ; idx_idx >= 0 ; idx_idx -= 1) {
	    const netrange_t&idx_range = dims[idx_idx];

	      // It is possible to skip dimensions by not providing a identifier
	      // name for it. E.g. `int x[1][2][3]; foreach(x[a,,b]) ...`
	    if (index_vars_[idx_idx].nil())
		  continue;

	      // Get the $high and $low constant values for this slice
	      // of the array.
	    NetEConst*left_expr = make_const_val_s(idx_range.get_msb());
	    NetEConst*right_expr = make_const_val_s(idx_range.get_lsb());

	    bool up = idx_range.get_msb() < idx_range.get_lsb();

	    left_expr->set_line(*this);
	    right_expr->set_line(*this);

	    pform_name_t idx_name;
	    idx_name.push_back(name_component_t(index_vars_[idx_idx]));
	    NetNet*idx_sig = des->find_signal(scope, idx_name);
	    ivl_assert(*this, idx_sig);

	      // Make the condition expression <idx> {<,>}= $right(slice)
	    NetESignal*idx_expr = new NetESignal(idx_sig);
	    idx_expr->set_line(*this);

	    NetEBComp*cond_expr = new NetEBComp(up ? 'L' : 'G', idx_expr, right_expr);
	    cond_expr->set_line(*this);

	      // Make the step statement: <idx> {+,-}= 1
	    NetAssign_*idx_lv = new NetAssign_(idx_sig);
	    NetEConst*step_val = make_const_val_s(1);
	    NetAssign*step = new NetAssign(idx_lv, up ? '+' : '-', step_val);
	    step->set_line(*this);

	    stmt = new NetForLoop(idx_sig, left_expr, cond_expr, sub, step);
	    stmt->set_line(*this);

	    sub = stmt;
      }

        // If there are no loop variables elide the whole block
      if (!stmt) {
	    delete sub;
	    return new NetBlock(NetBlock::SEQU, 0);
      }

      return stmt;
}

/*
 * Elaborate the PForStatement as discovered by the parser into a
 * NetForLoop object. The parser detects the:
 *
 *  - index variable (name1_)  (optional)
 *  - initial value (expr1_)   (only if name1_ is present)
 *  - condition expression (cond_) (optional)
 *  - step statement (step_)   (optional)
 *  - sub-statement (statement_)
 *
 * The rules that lead to the PForStatment look like:
 *
 *    for ( <name1_> = <expr1_> ; <cond_> ; <step_> ) <statement_>
 *    for ( ; <cond_ ; <step_> ) <statement_>
 */
NetProc* PForStatement::elaborate(Design*des, NetScope*scope) const
{
      NetExpr*initial_expr;
      NetNet*sig;
      bool error_flag = false;
      ivl_assert(*this, scope);

      if (!name1_) {
	    // If there is no initial assignment expression, then mark that
	    // fact with null pointers.
	    ivl_assert(*this, !expr1_);
	    sig = nullptr;
	    initial_expr = nullptr;

      } else if (const PEIdent*id1 = dynamic_cast<const PEIdent*>(name1_)) {
	    // If there is an initialization assignment, make the expression,
	    // and later the initial assignment to the condition variable. The
	    // statement in the for loop is very specifically an assignment.
	    symbol_search_results sr;
	    symbol_search(id1, des, scope, id1->path(), id1->lexical_pos(), &sr);
	    sig = sr.path_tail.empty() ? sr.net : nullptr;
	    if (sig == 0) {
		  cerr << id1->get_fileline() << ": register ``" << id1->path()
		       << "'' unknown in " << scope_path(scope) << "." << endl;
		  des->errors += 1;
		  return 0;
	    }

	    // Make the r-value of the initial assignment, and size it
	    // properly. Then use it to build the assignment statement.
	    initial_expr = elaborate_rval_expr(des, scope, sig->net_type(),
					       expr1_);
	    if (!initial_expr)
		  error_flag = true;

	    if (debug_elaborate && initial_expr) {
		  cerr << get_fileline() << ": debug: FOR initial assign: "
		       << sig->name() << " = " << *initial_expr << endl;
	    }

      } else {
	    cerr << get_fileline() << ": internal error: "
		 << "Index name " << *name1_ << " is not a PEIdent." << endl;
	    des->errors += 1;
	    return 0;
      }

      // Elaborate the statement that is contained in the for
      // loop. If there is an error, this will return 0 and I should
      // skip the append. No need to worry, the error has been
      // reported so it's OK that the netlist is bogus.
      NetProc*sub;
      if (statement_) {
	    sub = statement_->elaborate(des, scope);
	    if (sub == 0)
		  error_flag = true;
      } else {
	    sub = new NetBlock(NetBlock::SEQU, 0);
      }

      // Now elaborate the for_step statement. I really should do
      // some error checking here to make sure the step statement
      // really does step the variable.
      NetProc*step = nullptr;
      if (step_) {
	    step = step_->elaborate(des, scope);
	    if (!step)
		  error_flag = true;
      }

      // Elaborate the condition expression. Try to evaluate it too,
      // in case it is a constant. This is an interesting case
      // worthy of a warning.
      NetExpr*ce = nullptr;
      if (cond_) {
	    ce = elab_and_eval(des, scope, cond_, -1);
	    if (!ce)
		  error_flag = true;
	    if (dynamic_cast<NetEConst*>(ce)) {
		  cerr << get_fileline() << ": warning: condition expression "
			"of for-loop is constant." << endl;
	    }
      }

      // Error recovery - if we failed to elaborate any of the loop
      // expressions, give up now. Error counts where handled elsewhere.
      if (error_flag) {
	    if (initial_expr) delete initial_expr;
	    if (ce) delete ce;
	    if (step) delete step;
	    if (sub) delete sub;
	    return 0;
      }

      // All done, build up the loop. Note that sig and initial_expr may be
      // nil. But if one is nil, then so is the other. The follow-on code
      // can handle that case, but let's make sure with an assert that we
      // have a consistent input.
      ivl_assert(*this, sig || !initial_expr);

      ce = condition_reduce(des, ce);
      NetForLoop*loop = new NetForLoop(sig, initial_expr, ce, sub, step);
      loop->set_line(*this);
      return loop;
}

/*
 * (See the PTask::elaborate methods for basic common stuff.)
 *
 * The return value of a function is represented as a reg variable
 * within the scope of the function that has the name of the
 * function. So for example with the function:
 *
 *    function [7:0] incr;
 *      input [7:0] in1;
 *      incr = in1 + 1;
 *    endfunction
 *
 * The scope of the function is <parent>.incr and there is a reg
 * variable <parent>.incr.incr. The elaborate_1 method is called with
 * the scope of the function, so the return reg is easily located.
 *
 * The function parameters are all inputs, except for the synthetic
 * output parameter that is the return value. The return value goes
 * into port 0, and the parameters are all the remaining ports.
 */

void PFunction::elaborate(Design*des, NetScope*scope) const
{
      if (scope->elab_stage() > 2)
            return;

      scope->set_elab_stage(3);

      NetFuncDef*def = scope->func_def();
      if (def == 0) {
	    cerr << get_fileline() << ": internal error: "
		 << "No function definition for function "
		 << scope_path(scope) << endl;
	    des->errors += 1;
	    return;
      }
      ivl_assert(*this, def);

      NetProc*st;
      if (statement_ == 0) {
	    st = new NetBlock(NetBlock::SEQU, 0);
      } else {
	    st = statement_->elaborate(des, scope);
	    if (st == 0) {
		  cerr << statement_->get_fileline() << ": error: Unable to elaborate "
			  "statement in function " << scope->basename() << "." << endl;
		  scope->is_const_func(true); // error recovery
		  des->errors += 1;
		  return;
	    }
      }

	// Handle any variable initialization statements in this scope.
	// For automatic functions, these statements need to be executed
	// each time the function is called, so insert them at the start
	// of the elaborated definition. For static functions, put them
	// in a separate process that will be executed before the start
	// of simulation.
      if (is_auto_) {
	      // Get the NetBlock of the statement. If it is not a
	      // NetBlock then create one to wrap the initialization
	      // statements and the original statement.
	    NetBlock*blk = dynamic_cast<NetBlock*> (st);
	    if ((blk == 0) && (var_inits.size() > 0)) {
		  blk = new NetBlock(NetBlock::SEQU, 0);
		  blk->set_line(*this);
		  blk->append(st);
		  st = blk;
	    }
	    for (unsigned idx = var_inits.size(); idx > 0; idx -= 1) {
		  NetProc*tmp = var_inits[idx-1]->elaborate(des, scope);
		  if (tmp) blk->prepend(tmp);
	    }
      } else {
	    elaborate_var_inits_(des, scope);
      }

      def->set_proc(st);
}

NetProc* PRelease::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      if (scope->is_auto() && lval_->has_aa_term(des, scope)) {
	    cerr << get_fileline() << ": error: automatically allocated "
                    "variables may not be assigned values using procedural "
	            "force statements." << endl;
	    des->errors += 1;
	    return 0;
      }

      auto lval = elaborate_proc_cassign_lval_(des, scope, *this, lval_, true);
      if (lval == 0)
	    return 0;

      NetRelease*dev = new NetRelease(lval);
      dev->set_line( *this );
      return dev;
}

NetProc* PRepeat::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      NetExpr*expr = elab_and_eval(des, scope, expr_, -1);
      if (expr == 0) {
	    cerr << get_fileline() << ": Unable to elaborate"
		  " repeat expression." << endl;
	    des->errors += 1;
	    return 0;
      }
      if (is_whole_unpacked_array_expr(expr)) {
	    cerr << get_fileline() << ": error: a whole unpacked array "
		    "cannot be used as a repeat count." << endl;
	    cerr << get_fileline() << ":      : use .size() or a "
		    "reduction method to get a scalar value." << endl;
	    des->errors += 1;
	    delete expr;
	    return 0;
      }
	// If the expression is real, convert to an integer. 64 bits
	// should be more enough for any real use case.
      if (expr->expr_type() == IVL_VT_REAL)
	    expr = cast_to_int4(expr, 64);

      NetProc*stat;
      if (statement_)
	    stat = statement_->elaborate(des, scope);
      else
	    stat = new NetBlock(NetBlock::SEQU, 0);
      if (stat == 0) return 0;

	// Elide loops that have no iterations. Keep single iterations to
	// preserve the loop targets of break and continue statements.
      if (const NetEConst*ce = dynamic_cast<NetEConst*>(expr)) {
	    long val = ce->value().as_long();
	    if (val <= 0) {
		  delete expr;
		  delete stat;
		  return new NetBlock(NetBlock::SEQU, 0);
	    }
      }

      NetRepeat*proc = new NetRepeat(expr, stat);
      proc->set_line( *this );
      return proc;
}

NetProc* PReturn::elaborate(Design*des, NetScope*scope) const
{
      NetScope*target = scope;

      if (des->is_in_fork()) {
	    cerr << get_fileline() << ": error: "
		 << "Return statement is not allowed within fork-join block." << endl;
	    des->errors += 1;
	    return 0;
      }

      for (;;) {
	    if (target == 0) {
		  cerr << get_fileline() << ": error: "
		       << "Return statement is not in a function or task."
		       << endl;
		  des->errors += 1;
		  return 0;
	    }

	    if (target->type() == NetScope::FUNC)
		  break;
	    if (target->type() == NetScope::TASK)
		  break;

	    if (target->type()==NetScope::BEGIN_END) {
		  target = target->parent();
		  continue;
	    }

	    cerr << get_fileline() << ": error: "
		 << "Cannot \"return\" from this scope: " << scope_path(target) << endl;
	    des->errors += 1;
	    return 0;
      }

      if (target->type() == NetScope::TASK) {
	    if (expr_) {
		  cerr << get_fileline() << ": error: "
		       << "A value cannot be returned from a task." << endl;
		  des->errors += 1;
		  return 0;
	    }
	    NetDisable *disa = new NetDisable(target, true);
	    disa->set_line(*this);
	    return disa;
      }

      ivl_assert(*this, target->type() == NetScope::FUNC);

      if (target->func_def()->is_void() || target->is_constructor()) {
	    if (expr_) {
		  cerr << get_fileline() << ": error: "
		       << "A value can't be returned from a "
		       << (target->is_constructor() ? "constructor." : "void function.")
		       << endl;
		  des->errors += 1;
		  return 0;
	    }
	    NetDisable*disa = new NetDisable(target, true);
	    disa->set_line( *this );
	    return disa;
      }

      if (expr_ == 0) {
	    cerr << get_fileline() << ": error: "
		 << "Return from " << scope_path(target)
		 << " requires a return value expression." << endl;
	    des->errors += 1;
	    return 0;
      }

      NetNet*res = target->find_signal(target->basename());
      ivl_assert(*this, res);
      NetAssign_*lv = new NetAssign_(res);

      NetExpr*val = elaborate_rval_expr(des, scope, res->net_type(), expr_);

      NetBlock*proc = new NetBlock(NetBlock::SEQU, 0);
      proc->set_line( *this );

      NetAssign*assn = new NetAssign(lv, val);
      assn->set_line( *this );
      proc->append(assn);

      NetDisable*disa = new NetDisable(target, true);
      disa->set_line( *this );
      proc->append( disa );

      return proc;
}

/*
 * A task definition is elaborated by elaborating the statement that
 * it contains, and connecting its ports to NetNet objects. The
 * netlist doesn't really need the array of parameters once elaboration
 * is complete, but this is the best place to store them.
 *
 * The first elaboration pass finds the reg objects that match the
 * port names, and creates the NetTaskDef object. The port names are
 * in the form task.port.
 *
 *      task foo;
 *        output blah;
 *        begin <body> end
 *      endtask
 *
 * So in the foo example, the PWire objects that represent the ports
 * of the task will include a foo.blah for the blah port. This port is
 * bound to a NetNet object by looking up the name. All of this is
 * handled by the PTask::elaborate_sig method and the results stashed
 * in the created NetTaskDef attached to the scope.
 *
 * Elaboration pass 2 for the task definition causes the statement of
 * the task to be elaborated and attached to the NetTaskDef object
 * created in pass 1.
 *
 * NOTE: I am not sure why I bothered to prepend the task name to the
 * port name when making the port list. It is not really useful, but
 * that is what I did in pform_make_task_ports, so there it is.
 */

void PTask::elaborate(Design*des, NetScope*task) const
{
      NetTaskDef*def = task->task_def();
      ivl_assert(*this, def);

      NetProc*st;
      if (statement_ == 0) {
	    st = new NetBlock(NetBlock::SEQU, 0);

      } else {

	    st = statement_->elaborate(des, task);
	    if (st == 0) {
		  cerr << statement_->get_fileline() << ": Unable to elaborate "
			"statement in task " << scope_path(task)
		       << " at " << get_fileline() << "." << endl;
		  return;
	    }
      }

	// Handle any variable initialization statements in this scope.
	// For automatic tasks , these statements need to be executed
	// each time the task is called, so insert them at the start
	// of the elaborated definition. For static tasks, put them
	// in a separate process that will be executed before the start
	// of simulation.
      if (is_auto_) {
	      // Get the NetBlock of the statement. If it is not a
	      // NetBlock then create one to wrap the initialization
	      // statements and the original statement.
	    NetBlock*blk = dynamic_cast<NetBlock*> (st);
	    if ((blk == 0) && (var_inits.size() > 0)) {
		  blk = new NetBlock(NetBlock::SEQU, 0);
		  blk->set_line(*this);
		  blk->append(st);
		  st = blk;
	    }
	    for (unsigned idx = var_inits.size(); idx > 0; idx -= 1) {
		  NetProc*tmp = var_inits[idx-1]->elaborate(des, task);
		  if (tmp) blk->prepend(tmp);
	    }
      } else {
	    elaborate_var_inits_(des, task);
      }

      def->set_proc(st);
}

NetProc* PTrigger::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      symbol_search_results sr;
      if (!symbol_search(this, des, scope, event_, lexical_pos(), &sr)) {
	    cerr << get_fileline() << ": error: event <" << event_ << ">"
		 << " not found." << endl;
	    if (sr.decl_after_use) {
		  cerr << sr.decl_after_use->get_fileline() << ":      : "
			  "A symbol with that name was declared here. "
			  "Check for declaration after use." << endl;
	    }
	    des->errors += 1;
	    return 0;
      }
      if (!sr.require_non_type(this, des, "as a named event"))
	    return nullptr;

      if (!sr.eve && is_vif_member_path(sr)) {
	    cerr << get_fileline() << ": sorry: Triggering a named event"
	         << " through a virtual interface is not supported ("
	         << event_ << ")." << endl;
	    des->errors += 1;
	    return 0;
      }

	// The event may be a property of a class. Then it is either
	// the event of an object, or a static event, which is a named
	// event in the scope of the class.
      NetEvent*eve = sr.eve;
      NetExpr*obj_event = nullptr;
      if (!eve && test_class_event(des, scope, *this, sr, eve, obj_event)) {
	    if (obj_event)
		  return make_class_event_task(*this, "$ivl_class_event$trigger",
					       obj_event);
	    if (!eve)
		  return nullptr;
      }

      if (!eve) {
	    cerr << get_fileline() << ": error:  <" << event_ << ">"
		 << " is not a named event." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (!check_event_select(des, event_.back())) return nullptr;

      NetEvTrig*trig = new NetEvTrig(eve);
      trig->set_line(*this);
      return trig;
}

NetProc* PNBTrigger::elaborate(Design*des, NetScope*scope) const
{
      ivl_assert(*this, scope);

      symbol_search_results sr;
      if (!symbol_search(this, des, scope, event_, lexical_pos(), &sr)) {
	    cerr << get_fileline() << ": error: event <" << event_ << ">"
		 << " not found." << endl;
	    if (sr.decl_after_use) {
		  cerr << sr.decl_after_use->get_fileline() << ":      : "
			  "A symbol with that name was declared here. "
			  "Check for declaration after use." << endl;
	    }
	    des->errors += 1;
	    return 0;
      }
      if (!sr.require_non_type(this, des, "as a named event"))
	    return nullptr;

	// See PTrigger::elaborate() about the events of classes.
      NetEvent*eve = sr.eve;
      NetExpr*obj_event = nullptr;
      if (!eve && test_class_event(des, scope, *this, sr, eve, obj_event)) {
	    if (obj_event) {
		  cerr << get_fileline() << ": sorry: ->> is not supported "
			"for the event of a class object (" << event_
		       << ")." << endl;
		  des->errors += 1;
		  delete obj_event;
		  return nullptr;
	    }
	    if (!eve)
		  return nullptr;
      }

      if (eve == 0) {
	    cerr << get_fileline() << ": error:  <" << event_ << ">"
		 << " is not a named event." << endl;
	    des->errors += 1;
	    return 0;
      }

      if (!check_event_select(des, event_.back())) return nullptr;

      NetExpr*dly = 0;
      if (dly_) dly = elab_and_eval(des, scope, dly_, -1);
      NetEvNBTrig*trig = new NetEvNBTrig(eve, dly);
      trig->set_line(*this);
      return trig;
}

/*
 * The while loop is fairly directly represented in the netlist.
 */
NetProc* PWhile::elaborate(Design*des, NetScope*scope) const
{
      NetExpr*ce = elab_and_eval(des, scope, cond_, -1);
      NetProc*sub;
      if (statement_)
	    sub = statement_->elaborate(des, scope);
      else
	    sub = new NetBlock(NetBlock::SEQU, 0);
      if (ce == 0 || sub == 0) {
	    delete ce;
	    delete sub;
	    return 0;
      }
      ce = condition_reduce(des, ce);
      NetWhile*loop = new NetWhile(ce, sub);
      loop->set_line(*this);
      return loop;
}

bool PProcess::elaborate(Design*des, NetScope*scope) const
{
      scope->in_final(type() == IVL_PR_FINAL);
      NetProc*cur;
      const PEventStatement*evst = dynamic_cast<const PEventStatement*>(statement_);
      if (evst && ((type() == IVL_PR_ALWAYS) || (type() == IVL_PR_ALWAYS_FF)))
	    cur = evst->elaborate_process(des, scope);
      else
	    cur = statement_->elaborate(des, scope);
      scope->in_final(false);
      if (cur == 0) {
	    return false;
      }

      NetProcTop*top=new NetProcTop(scope, type(), cur);
      ivl_assert(*this, top);

	// Evaluate the attributes for this process, if there
	// are any. These attributes are to be attached to the
	// NetProcTop object.
      struct attrib_list_t*attrib_list;
      unsigned attrib_list_n = 0;
      attrib_list = evaluate_attributes(attributes, attrib_list_n, des, scope);

      for (unsigned adx = 0 ;  adx < attrib_list_n ;  adx += 1)
	    top->attribute(attrib_list[adx].key,
			   attrib_list[adx].val);

      delete[]attrib_list;

      top->set_line(*this);
      des->add_process(top);

	/* Detect the special case that this is a combinational
	always block. We want to attach an _ivl_schedule_push
	attribute to this process so that it starts up and
	gets into its wait statement before non-combinational
	code is executed. */
      do {
	    if ((top->type() != IVL_PR_ALWAYS) &&
	        (top->type() != IVL_PR_ALWAYS_COMB) &&
	        (top->type() != IVL_PR_ALWAYS_FF) &&
	        (top->type() != IVL_PR_ALWAYS_LATCH))
		  break;

	    NetEvWait*st = dynamic_cast<NetEvWait*>(top->statement());
	    if (st == 0)
		  break;

	    if (st->nevents() != 1)
		  break;

	    NetEvent*ev = st->event(0);

	    if (ev->nprobe() == 0)
		  break;

	    bool anyedge_test = true;
	    for (unsigned idx = 0 ;  anyedge_test && (idx<ev->nprobe())
		       ; idx += 1) {
		  const NetEvProbe*pr = ev->probe(idx);
		  if (pr->edge() != NetEvProbe::ANYEDGE)
			anyedge_test = false;
	    }

	    if (! anyedge_test)
		  break;

	    top->attribute(perm_string::literal("_ivl_schedule_push"),
			   verinum(1));
      } while (0);

      return true;
}

static std::string ordinary_path_condition_name(Design*des, NetScope*scope,
                                               const PExpr*expr,
                                               bool require_scalar_declaration = false)
{
      const PEIdent*id = dynamic_cast<const PEIdent*>(expr);
      if (!id || id->path().is_scoped() || id->path().name.size() != 1
          || !id->path().name.front().index.empty()) return {};
      NetNet*sig = des->find_signal(scope, id->path().name);
      if (!sig || sig->scope() != scope || sig->vector_width() != 1
          || sig->unpacked_dimensions()) return {};
      if (sig->data_type() != IVL_VT_LOGIC && sig->data_type() != IVL_VT_BOOL)
            return {};
      if (require_scalar_declaration && sig->packed_dimensions()) return {};
      return sig->name().str();
}

// Preserve source condition identity, not its optimized condition nexus.
// Bare names are their own keys. A leading space distinguishes a source
// expression from an identifier, including an escaped name starting with ! or ~.
// Comparison and logical keys preserve operand lengths and grouping. The SDF
// parser constructs the same keys.
static std::string ordinary_path_condition_key(Design*des, NetScope*scope,
                                              const PExpr*expr,
                                              std::string&text, bool top = true)
{
      if (const auto*unary = dynamic_cast<const PEUnary*>(expr)) {
            const char op = unary->get_op();
            if (!top || (op != '~' && op != '!')) return {};
            std::string name = ordinary_path_condition_name(des, scope, unary->get_expr(), true);
            if (name.empty()) return {};
            text = std::string(1, op) + "\\" + name + " ";
            return std::string(" ") + op + name;
      }
      const PEBinary*binary = dynamic_cast<const PEBinary*>(expr);
      if (!binary) {
            std::string name = ordinary_path_condition_name(des, scope, expr);
            if (!name.empty()) text = "\\" + name + " ";
            return name;
      }

      if (binary->peek_opcode() == 'e' || binary->peek_opcode() == 'E') {
            const bool case_equal = binary->peek_opcode() == 'E';
            std::string name = ordinary_path_condition_name(des, scope,
                                                   binary->peek_left(), true);
            const PENumber*number = dynamic_cast<const PENumber*>(binary->peek_right());
            if (name.empty() || !number) return {};
            const verinum&value = number->value();
            if (!value.has_len() || value.len() != 1 || value.has_sign()
                || value.is_single() || !value.is_defined()) return {};
            std::ostringstream key;
            key << (case_equal ? " C" : " E") << name.size() << ':' << name
                << (value.is_zero() ? '0' : '1');
            text = "(\\" + name + (case_equal ? "  === 1'b" : "  == 1'b") +
                  (value.is_zero() ? "0)" : "1)");
            return key.str();
      }

      if (binary->peek_opcode() == 'a' || binary->peek_opcode() == 'o') {
            std::string left_text, right_text;
            std::string left = ordinary_path_condition_key(des, scope,
                                              binary->peek_left(), left_text, false);
            std::string right = ordinary_path_condition_key(des, scope,
                                              binary->peek_right(), right_text, false);
            // Logical leaves must be comparisons, not bare names or constants.
            if (left.empty() || right.empty()
                || left[0] != ' ' || right[0] != ' ') return {};
            const bool is_or = binary->peek_opcode() == 'o';
            text = "(" + left_text + (is_or ? " || " : " && ") + right_text + ")";
            return (is_or ? " O" : " A") + left + right;
      }

      return {};
}

static bool constant_packed_bit(Design*des, NetScope*scope, const name_component_t&term,
                                const NetNet*net, int&index, const char*role = "module path")
{
      PExpr*select = term.index.front().msb;
      std::unique_ptr<NetExpr> expr(elab_and_eval(des, scope, select, -1, true));
      const auto val = dynamic_cast<NetEConst*>(expr.get());
      long bit;
      if (!val || !val->value().try_long(bit) || net->packed_dimensions() != 1 ||
          net->unpacked_dimensions() || !net->sb_is_valid({}, bit) || (long)(int)bit != bit) {
            cerr << select->get_fileline() << ": error: Expected an in-range constant " << role << " bit." << endl;
            des->errors += 1;
            return false;
      }
      index = bit;
      return true;
}

void PSpecPath::elaborate(Design*des, NetScope*scope) const
{
      uint64_t delay_value[12];
      unsigned ndelays = 0;

	/* Do not elaborate specify delay paths if this feature is
	   turned off. */
      if (!gn_specify_blocks_flag) return;

      ivl_assert(*this, conditional || (condition==0));

      ndelays = delays.size();
      if (ndelays > 12) ndelays = 12;

      check_for_inconsistent_delays(scope);

	/* Elaborate the delay values themselves. Remember to scale
	   them for the timescale/precision of the scope. */
      for (unsigned idx = 0 ;  idx < ndelays ;  idx += 1) {
	    PExpr*exp = delays[idx];
	    NetExpr*cur = elab_and_eval(des, scope, exp, -1);

	    if (const NetEConst*con = dynamic_cast<NetEConst*> (cur)) {
		  verinum fn = con->value();
		  delay_value[idx] = des->scale_to_precision(fn.as_ulong64(),
		                                             scope);

	    } else if (const NetECReal*rcon = dynamic_cast<NetECReal*>(cur)) {
		  delay_value[idx] = get_scaled_time_from_real(des, scope,
		                                               rcon);

	    } else {
		  cerr << get_fileline() << ": error: Path delay value "
		       << "must be constant (" << *cur << ")." << endl;
		  delay_value[idx] = 0;
		  des->errors += 1;
	    }
	    delete cur;
      }

      switch (delays.size()) {
	  case 1:
	  case 2:
	  case 3:
	  case 6:
	  case 12:
	    break;
	  default:
	    cerr << get_fileline() << ": error: Incorrect delay configuration."
		 << " Given " << delays.size() << " delay expressions." << endl;
	    ndelays = 1;
	    des->errors += 1;
	    break;
      }

      NetNet*condit_sig = 0;
      if (conditional && condition) {

	    NetExpr*tmp = elab_and_eval(des, scope, condition, -1);
	    ivl_assert(*condition, tmp);

	      // FIXME: Look for constant expressions here?

	      // Get a net form.
	    condit_sig = tmp->synthesize(des, scope, tmp);
	    ivl_assert(*condition, condit_sig);
      }

	/* A parallel connection does not support more than a one to one
	   connection (source/destination). */
      if (! full_flag_ && ((src.size() != 1) || (dst.size() != 1))) {
	    /* To be compatible with NC-Verilog we allow a parallel connection
	     * with multiple sources/destinations if all the paths are only a
	     * single bit wide (a scalar or a one bit vector). */
	    bool all_single = true;
	    typedef std::vector<name_component_t>::const_iterator str_vec_iter;
	    for (str_vec_iter cur = src.begin();
		 ( cur != src.end() && all_single); ++ cur) {
		  const NetNet *psig = scope->find_signal(cur->name);
		    /* We will report a missing signal as invalid later. For
		     * now assume it's a single bit. */
		  if (psig == 0) continue;
		  if (psig->vector_width() != 1) all_single = false;
	    }
	    for (str_vec_iter cur = dst.begin();
		 ( cur != dst.end() && all_single); ++ cur) {
		  const NetNet *psig = scope->find_signal(cur->name);
		    /* The same as above for source paths. */
		  if (psig == 0) continue;
		  if (psig->vector_width() != 1) all_single = false;
	    }

	    if (! all_single) {
		  cerr << get_fileline() << ": error: Parallel connections "
		          "only support one source/destination path found ("
		       << src.size() << "/" << dst.size() << ")." << endl;
		  des->errors += 1;
	    }
      }

	/* Create all the various paths from the path specifier. */
      typedef std::vector<name_component_t>::const_iterator str_vector_iter;
      for (str_vector_iter cur = dst.begin()
		 ; cur != dst.end() ; ++ cur ) {

	    if (debug_elaborate) {
		  cerr << get_fileline() << ": debug: Path to " << (*cur);
		  if (condit_sig)
			cerr << " if " << condit_sig->name();
		  else if (conditional)
			cerr << " ifnone";
		  cerr << " from ";
	    }

	    NetNet*dst_sig = scope->find_signal(cur->name);
	    if (dst_sig == 0) {
		  cerr << get_fileline() << ": error: No wire '"
		       << *cur << "' in this module." << endl;
		  des->errors += 1;
		  continue;
	    }

	    int dst_index = 0;
            if (!cur->index.empty() && !constant_packed_bit(des, scope, *cur, dst_sig, dst_index))
                  continue;
            unsigned long dst_wid = cur->index.empty() ? dst_sig->vector_width() : 1;

	    if (dst_sig->port_type() != NetNet::POUTPUT
		&& dst_sig->port_type() != NetNet::PINOUT) {

		  cerr << get_fileline() << ": error: Path destination "
		       << *cur << " must be an output or inout port." << endl;
		  des->errors += 1;
	    }

	    NetDelaySrc*path = new NetDelaySrc(scope, scope->local_symbol(),
					       src.size(), condit_sig,
					       conditional, !full_flag_);
	    path->set_line(*this);
            path->dst_selected = !cur->index.empty();
            path->dst_index = dst_index;
	    path->sdf_condition = ordinary_path_condition_key(des, scope, condition,
						path->sdf_condition_text);

	      // An edge sensitive path has either a data source
	      // expression or an explicit edge keyword. When neither is
	      // present the path is a simple (non-edge) path. Note that
	      // edge==0 with a data source expression is BOTH edges.
	    if (data_source_expression || edge != 0) {
		  if (edge >= 0) path->set_posedge();
		  if (edge <= 0) path->set_negedge();
	    }

	    switch (ndelays) {
		case 12:
		  path->set_delays(delay_value[0],  delay_value[1],
				   delay_value[2],  delay_value[3],
				   delay_value[4],  delay_value[5],
				   delay_value[6],  delay_value[7],
				   delay_value[8],  delay_value[9],
				   delay_value[10], delay_value[11]);
		  break;
		case 6:
		  path->set_delays(delay_value[0], delay_value[1],
				   delay_value[2], delay_value[3],
				   delay_value[4], delay_value[5]);
		  break;
		case 3:
		  path->set_delays(delay_value[0], delay_value[1],
				   delay_value[2]);
		  break;
		case 2:
		  path->set_delays(delay_value[0], delay_value[1]);
		  break;
		case 1:
		  path->set_delays(delay_value[0]);
		  break;
	    }

	    unsigned idx = 0;
	    for (str_vector_iter cur_src = src.begin()
		       ; cur_src != src.end() ; ++ cur_src ) {
		  NetNet*src_sig = scope->find_signal(cur_src->name);
		  if (src_sig == 0) {
			cerr << get_fileline() << ": error: No wire '"
			     << *cur_src << "' in this module." << endl;
			des->errors += 1;
			continue;
		  }

		  if (debug_elaborate) {
			if (cur_src != src.begin()) cerr << " and ";
			cerr << src_sig->name();
		  }

		  if (!cur_src->index.empty() || path->dst_selected) {
                        const auto*expr = dynamic_cast<const PENumber*>(data_source_expression);
                        const bool scalar_edge = cur_src->index.empty() &&
                              src_sig->vector_width() == 1 && edge && !polarity_ &&
                              expr && expr->value().len() == 1 &&
                              expr->value().get(0) == verinum::Vx;
                        const bool bit_pair = !cur_src->index.empty() &&
                              !edge && !data_source_expression;
                        if (full_flag_ || src.size() != 1 || dst.size() != 1 ||
                            !path->dst_selected || !(scalar_edge || bit_pair)) {
                              cerr << get_fileline() << ": sorry: unsupported selected module path." << endl;
                              des->errors += 1;
                              continue;
                        }
                        if (bit_pair) {
                              if (!constant_packed_bit(des, scope, *cur_src, src_sig, path->src_index))
                                    continue;
                              path->selected_source = src_sig;
                        }
                  }

                  if ( (src_sig->port_type() != NetNet::PINPUT)
		    && (src_sig->port_type() != NetNet::PINOUT) ) {

			cerr << get_fileline() << ": error: Path source "
			     << *cur_src << " must be an input or inout port."
			     << endl;
			des->errors += 1;
		  }

		    // For a parallel connection the source and destination
		    // must be the same width.
		  if (! full_flag_) {
			unsigned long src_wid = cur_src->index.empty() ? src_sig->vector_width() : 1;
			if (src_wid != dst_wid) {
			      cerr << get_fileline() << ": error: For a "
			              "parallel connection the "
			              "source/destination width must match "
			              "found (" << src_wid << "/" << dst_wid
			           << ")." << endl;
			      des->errors += 1;
			}
		  }

                  // Distinct module ports can share a driving nexus.
                  if (cur_src->index.empty() && src_sig->vector_width() == 1)
                        path->scalar_sources[idx] = src_sig;
		  connect(src_sig->pin(0), path->pin(idx));
		  idx += 1;
	    }
	    if (debug_elaborate) {
		  cerr << endl;
	    }

	    if (condit_sig)
		  connect(condit_sig->pin(0), path->pin(idx));

	    dst_sig->add_delay_path(path);
      }
}

/* Timing-check arguments are constant physical times in this module's units.
 * Keep them real until the runtime applies the module precision. */
static bool timing_check_constant(Design*des, NetScope*scope, PExpr*expr,
                                  const LineInfo&loc, const char*kind,
                                  const char*which, double&value, bool combined = false,
                                  bool retain_negative = false)
{
      // Timing-check limits may use specparams. Require a constant without
      // treating this timing context as a non-annotatable parameter use.
      std::unique_ptr<NetExpr> elaborated(elab_and_eval(des, scope, expr, -1,
                                                      true, true));
      bool valid = false;
      if (const auto*real = dynamic_cast<const NetECReal*>(elaborated.get())) {
	    value = real->value().as_double();
	    valid = true;
      } else if (const auto*bits = dynamic_cast<const NetEConst*>(elaborated.get())) {
	    if (bits->value().is_defined() && !bits->value().is_string()) {
		  value = bits->value().as_double();
		  valid = true;
	    }
      }
      if (!valid || !std::isfinite(value) || (value < 0.0 && !combined)) {
	    cerr << loc.get_fileline() << ": error: " << kind << " " << which
		 << " must be a finite nonnegative constant." << endl;
	    des->errors += 1;
	    return false;
      }
      if (value < 0.0 && !retain_negative) {
            cerr << loc.get_fileline() << ": sorry: negative " << kind << " "
                 << which << " in " << scope_path(scope) << " is not currently supported; using zero." << endl;
            value = 0.0;
      }
      // The nonnegative VVP real grammar has no sign. IEEE negative zero
      // is the same timing value as zero, so emit its canonical form.
      if (value == 0.0) value = 0.0;
      return true;
}

static NetNet*timing_check_signal(Design*des, NetScope*scope,
                                 const pform_name_t&name, const LineInfo&loc,
                                 const char*kind, bool notifier,
                                 const char*event_role = "reference")
{
      const char*role = notifier ? "notifier" : event_role;
      if (name.size() != 1 || !name.front().index.empty()) {
	    cerr << loc.get_fileline() << ": error: " << kind << " " << role
		 << " must be an unselected local scalar signal." << endl;
	    des->errors += 1;
	    return nullptr;
      }
      NetNet*sig = scope->find_signal(name.front().name);
      if (!sig || sig->vector_width() != 1 || sig->packed_dimensions() != 0
	  || sig->unpacked_dimensions() != 0
	  || (sig->data_type() != IVL_VT_LOGIC && sig->data_type() != IVL_VT_BOOL)
	  || (notifier && sig->type() != NetNet::REG)) {
	    cerr << loc.get_fileline() << ": error: " << kind << " " << role
		 << (notifier ? " must be a local scalar variable."
		              : " must be a local scalar logic or bit signal.") << endl;
	    des->errors += 1;
	    return nullptr;
      }
      return sig;
}

/* Preserve a small local qualifier directly, without adding a Boolean net or
 * gating the physical timing signal. Check the parsed shape before expression
 * optimization so unsupported expressions cannot become accidentally admitted. */
static bool timing_check_condition(NetScope*scope, const PExpr*expr,
                                    bool extended,
                                    NetNet*&signal, ivl_tchk_cond_t&kind)
{
      signal = nullptr;
      kind = IVL_TCHK_COND_NONE;
      if (!expr) return true;
      const PEIdent*id = dynamic_cast<const PEIdent*>(expr);
      kind = IVL_TCHK_COND_BARE;
      if (const PEUnary*unary = dynamic_cast<const PEUnary*>(expr)) {
            if (!extended || unary->get_op() != '~') return false;
            id = dynamic_cast<const PEIdent*>(unary->get_expr());
            if (!id) return false;
            kind = IVL_TCHK_COND_BIT_NOT;
      } else if (!id) {
            const PEBComp*comparison = dynamic_cast<const PEBComp*>(expr);
            if (!comparison) return false;
            id = dynamic_cast<const PEIdent*>(comparison->peek_left());
            const PENumber*number =
                  dynamic_cast<const PENumber*>(comparison->peek_right());
            if (!id || !number) return false;
            const verinum&value = number->value();
            if (!value.has_len() || value.len() != 1 || value.has_sign()
                || value.is_single() || value.is_string() || !value.is_defined())
                  return false;
            switch (comparison->peek_opcode()) {
                case 'E':
                  kind = value.is_zero() ? IVL_TCHK_COND_CASE_EQ0 : IVL_TCHK_COND_CASE_EQ1;
                  break;
                case 'N':
                  if (!extended) return false;
                  kind = value.is_zero() ? IVL_TCHK_COND_CASE_NE0 : IVL_TCHK_COND_CASE_NE1;
                  break;
                case 'e':
                  if (!extended) return false;
                  kind = value.is_zero() ? IVL_TCHK_COND_LOGIC_EQ0 : IVL_TCHK_COND_LOGIC_EQ1;
                  break;
                case 'n':
                  if (!extended) return false;
                  kind = value.is_zero() ? IVL_TCHK_COND_LOGIC_NE0 : IVL_TCHK_COND_LOGIC_NE1;
                  break;
                default:
                  return false;
            }
      }
      if (id->path().package || id->path().name.size() != 1
          || !id->path().name.front().index.empty()) return false;
      signal = scope->find_signal(id->path().name.front().name);
      return signal && signal->scope() == scope && signal->vector_width() == 1
          && signal->packed_dimensions() == 0 && signal->unpacked_dimensions() == 0
          && (signal->data_type() == IVL_VT_LOGIC || signal->data_type() == IVL_VT_BOOL);
}

static bool pulse_timing_check_condition(Design*des, NetScope*scope,
                                         const LineInfo&loc, const char*kind,
                                         const PExpr*expr, NetNet*&signal,
                                         ivl_tchk_cond_t&condition_kind)
{
      if (timing_check_condition(scope, expr, true, signal, condition_kind))
            return true;

      const PEUnary*unary = dynamic_cast<const PEUnary*>(expr);
      if (unary && unary->get_op() == '!') {
            cerr << unary->get_fileline() << ": sorry: " << kind
                 << " condition uses unsupported logical '!'. Standard SystemVerilog"
                 << " specify timing-check inversion uses '~'." << endl;
      } else {
            cerr << loc.get_fileline() << ": error: " << kind
                 << " condition must be a local scalar signal, its bitwise complement,"
                 << " or a comparison (===, !==, ==, !=) with 1'b0 or 1'b1." << endl;
      }
      des->errors += 1;
      return false;
}

void PWidth::elaborate(Design*des, NetScope*scope) const
{
      if (!gn_specify_blocks_flag) return;
      bool posedge = reference_->posedge;
      bool negedge = reference_->negedge;
      bool has_edge_list = !reference_->edges.empty();
      if (has_edge_list && !reference_->condition) {
            unsigned edges = 0;
            for (PTimingCheck::EdgeType edge : reference_->edges)
                  edges |= 1U << edge;
            // IEEE 1800 section 31.5 defines these lists as the keywords.
            const unsigned positive = (1U << PTimingCheck::EDGE_01)
                                    | (1U << PTimingCheck::EDGE_0X)
                                    | (1U << PTimingCheck::EDGE_X1);
            const unsigned negative = (1U << PTimingCheck::EDGE_10)
                                    | (1U << PTimingCheck::EDGE_1X)
                                    | (1U << PTimingCheck::EDGE_X0);
            posedge = edges == positive;
            negedge = edges == negative;
      }
      if (posedge == negedge || (has_edge_list && reference_->condition)) {
            cerr << get_fileline() << ": error: $width supports only"
                 << (has_edge_list ? " unconditional" : "")
                 << " posedge or negedge scalar reference events." << endl;
            des->errors += 1;
            return;
      }
      NetNet*condition;
      ivl_tchk_cond_t condition_kind;
      if (!pulse_timing_check_condition(des, scope, *this, "$width",
                                        reference_->condition.get(),
                                        condition, condition_kind))
            return;
      NetNet*reference = timing_check_signal(des, scope, reference_->name,
                                            *this, "$width", false);
      NetNet*notifier = notifier_ ? timing_check_signal(des, scope, *notifier_,
                                                      *this, "$width", true)
                                  : nullptr;
      if (!reference || (notifier_ && !notifier)) return;
      double limit = 0.0, threshold = 0.0;
      if (!timing_check_constant(des, scope, limit_.get(), *this,
                                 "$width", "limit", limit)) return;
      if (threshold_ && !timing_check_constant(des, scope, threshold_.get(), *this,
                                              "$width", "threshold", threshold))
            return;
      std::unique_ptr<NetWidth> check(new NetWidth(scope, reference, notifier,
                                          posedge, limit, threshold,
                                         condition, condition_kind));
      check->set_line(*this);
      scope->add_width(std::move(check));
}

void PPeriod::elaborate(Design*des, NetScope*scope) const
{
      if (!gn_specify_blocks_flag) return;
      if (reference_->posedge == reference_->negedge
          || !reference_->edges.empty()) {
            cerr << get_fileline() << ": error: $period supports only"
                 << " posedge or negedge scalar reference events." << endl;
            des->errors += 1;
            return;
      }
      NetNet*condition;
      ivl_tchk_cond_t condition_kind;
      if (!pulse_timing_check_condition(des, scope, *this, "$period",
                                        reference_->condition.get(),
                                        condition, condition_kind))
            return;
      NetNet*reference = timing_check_signal(des, scope, reference_->name,
                                            *this, "$period", false);
      NetNet*notifier = notifier_ ? timing_check_signal(des, scope, *notifier_,
                                                      *this, "$period", true)
                                  : nullptr;
      if (!reference || (notifier_ && !notifier)) return;
      double limit = 0.0;
      if (!timing_check_constant(des, scope, limit_.get(), *this,
                                 "$period", "limit", limit)) return;
      std::unique_ptr<NetPeriod> check(new NetPeriod(scope, reference, notifier,
                                                   reference_->posedge, limit,
                                                   condition, condition_kind));
      check->set_line(*this);
      scope->add_period(std::move(check));
}

/* Two-event timing checks retain a qualifier independently for each event.
 * Edge-descriptor lists remain unsupported. */
static bool timing_check_event(Design*des, NetScope*scope, const LineInfo&loc,
                                const PTimingCheck::event_t&event,
                                const char*kind, const char*role, int&edge,
                                NetNet*&condition,
                                ivl_tchk_cond_t&condition_kind)
{
      if (!event.edges.empty() || (event.posedge && event.negedge)) {
            cerr << loc.get_fileline() << ": error: " << kind << " " << role
                 << " supports only scalar events with no edge,"
                 << " posedge or negedge." << endl;
            des->errors += 1;
            return false;
      }
      if (!timing_check_condition(scope, event.condition.get(), false,
                                  condition, condition_kind)) {
            cerr << loc.get_fileline() << ": error: " << kind << " " << role
                 << " condition must be a local scalar signal, or that signal"
                 << " === 1'b0 or === 1'b1." << endl;
            des->errors += 1;
            return false;
      }
      edge = event.posedge ? 1 : event.negedge ? -1 : 0;
      return true;
}

// A selected data event retains its vector and declared HDL index.
static NetNet* timing_check_data_port(Design*des, NetScope*scope,
                                   const pform_name_t&name, const LineInfo&loc,
                                   const char*kind, bool&selected, int&index)
{
      if (name.size() != 1 || name.front().index.size() != 1 ||
          name.front().index.front().sel != index_component_t::SEL_BIT)
            return timing_check_signal(des, scope, name, loc, kind, false, "data");
      NetNet*net = scope->find_signal(name.front().name);
      if (!net || net->packed_dimensions() != 1 || net->unpacked_dimensions() ||
          (net->data_type() != IVL_VT_LOGIC && net->data_type() != IVL_VT_BOOL)) {
            cerr << loc.get_fileline() << ": error: " << kind
                 << " data bit requires a local packed logic or bit vector." << endl;
            des->errors += 1;
            return nullptr;
      }
      if (!constant_packed_bit(des, scope, name.front(), net, index, "timing-check data")) return nullptr;
      selected = true;
      return net;
}

void PSetup::elaborate(Design*des, NetScope*scope) const
{
      if (!gn_specify_blocks_flag) return;
      int reference_edge, data_edge;
      NetNet*reference_condition, *data_condition;
      ivl_tchk_cond_t reference_condition_kind, data_condition_kind;
      if (!timing_check_event(des, scope, *this, *reference_, "$setup", "reference",
                              reference_edge, reference_condition,
                              reference_condition_kind) ||
          !timing_check_event(des, scope, *this, *data_, "$setup", "data",
                              data_edge, data_condition, data_condition_kind))
            return;
      NetNet*reference = timing_check_signal(des, scope, reference_->name,
                                             *this, "$setup", false);
      bool selected = false;
      int data_index = 0;
      NetNet*data = timing_check_data_port(des, scope, data_->name, *this,
                                       "$setup", selected, data_index);
      NetNet*notifier = notifier_ ? timing_check_signal(des, scope, *notifier_,
                                                       *this, "$setup", true)
                                  : nullptr;
      if (!reference || !data || (notifier_ && !notifier)) return;
      double limit = 0.0;
      if (!timing_check_constant(des, scope, limit_.get(), *this,
                                 "$setup", "limit", limit)) return;
      std::unique_ptr<NetSetup> check(new NetSetup(scope, reference, data,
                                          notifier, reference_edge, data_edge,
                                          limit, reference_condition,
                                          reference_condition_kind,
                                          data_condition, data_condition_kind));
      check->data_selected = selected;
      check->data_index = data_index;
      check->set_line(*this);
      scope->add_setup(std::move(check));
}

void PHold::elaborate(Design*des, NetScope*scope) const
{
      if (!gn_specify_blocks_flag) return;
      int reference_edge, data_edge;
      NetNet*reference_condition, *data_condition;
      ivl_tchk_cond_t reference_condition_kind, data_condition_kind;
      if (!timing_check_event(des, scope, *this, *reference_, "$hold", "reference",
                              reference_edge, reference_condition,
                              reference_condition_kind) ||
          !timing_check_event(des, scope, *this, *data_, "$hold", "data",
                              data_edge, data_condition, data_condition_kind))
            return;
      NetNet*reference = timing_check_signal(des, scope, reference_->name,
                                             *this, "$hold", false);
      bool selected = false;
      int data_index = 0;
      NetNet*data = timing_check_data_port(des, scope, data_->name, *this,
                                       "$hold", selected, data_index);
      NetNet*notifier = notifier_ ? timing_check_signal(des, scope, *notifier_,
                                                       *this, "$hold", true)
                                  : nullptr;
      if (!reference || !data || (notifier_ && !notifier)) return;
      double limit = 0.0;
      if (!timing_check_constant(des, scope, limit_.get(), *this,
                                 "$hold", "limit", limit)) return;
      std::unique_ptr<NetHold> check(new NetHold(scope, reference, data,
                                          notifier, reference_edge, data_edge,
                                          limit, reference_condition,
                                          reference_condition_kind,
                                          data_condition, data_condition_kind));
      check->data_selected = selected;
      check->data_index = data_index;
      check->set_line(*this);
      scope->add_hold(std::move(check));
}

void PRecovery::elaborate(Design*des, NetScope*scope) const
{
      if (!gn_specify_blocks_flag) return;
      int reference_edge, data_edge;
      NetNet*reference_condition, *data_condition;
      ivl_tchk_cond_t reference_condition_kind, data_condition_kind;
      if (!timing_check_event(des, scope, *this, *reference_, "$recovery", "reference",
                              reference_edge, reference_condition,
                              reference_condition_kind) ||
          !timing_check_event(des, scope, *this, *data_, "$recovery", "data",
                              data_edge, data_condition, data_condition_kind))
            return;
      NetNet*reference = timing_check_signal(des, scope, reference_->name,
                                             *this, "$recovery", false);
      NetNet*data = timing_check_signal(des, scope, data_->name,
                                        *this, "$recovery", false, "data");
      NetNet*notifier = notifier_ ? timing_check_signal(des, scope, *notifier_,
                                                       *this, "$recovery", true)
                                  : nullptr;
      if (!reference || !data || (notifier_ && !notifier)) return;
      double limit = 0.0;
      if (!timing_check_constant(des, scope, limit_.get(), *this,
                                 "$recovery", "limit", limit)) return;
      std::unique_ptr<NetRecovery> check(new NetRecovery(scope, reference, data,
                                          notifier, reference_edge, data_edge,
                                          limit, reference_condition,
                                          reference_condition_kind,
                                          data_condition, data_condition_kind));
      check->set_line(*this);
      scope->add_recovery(std::move(check));
}

void PRemoval::elaborate(Design*des, NetScope*scope) const
{
      if (!gn_specify_blocks_flag) return;
      int reference_edge, data_edge;
      NetNet*reference_condition, *data_condition;
      ivl_tchk_cond_t reference_condition_kind, data_condition_kind;
      if (!timing_check_event(des, scope, *this, *reference_, "$removal", "reference",
                              reference_edge, reference_condition,
                              reference_condition_kind) ||
          !timing_check_event(des, scope, *this, *data_, "$removal", "data",
                              data_edge, data_condition, data_condition_kind))
            return;
      NetNet*reference = timing_check_signal(des, scope, reference_->name,
                                             *this, "$removal", false);
      NetNet*data = timing_check_signal(des, scope, data_->name,
                                        *this, "$removal", false, "data");
      NetNet*notifier = notifier_ ? timing_check_signal(des, scope, *notifier_,
                                                       *this, "$removal", true)
                                  : nullptr;
      if (!reference || !data || (notifier_ && !notifier)) return;
      double limit = 0.0;
      if (!timing_check_constant(des, scope, limit_.get(), *this,
                                 "$removal", "limit", limit)) return;
      std::unique_ptr<NetRemoval> check(new NetRemoval(scope, reference, data,
                                          notifier, reference_edge, data_edge,
                                          limit, reference_condition,
                                          reference_condition_kind,
                                          data_condition, data_condition_kind));
      check->set_line(*this);
      scope->add_removal(std::move(check));
}

// Several timing declarations may request the same delayed copy (e.g. a
// shared clock in SETUPHOLD and RECREM). Keep one driver on that terminal.
class NetTimingCheckCopy : public NetBUFZ {
public:
      NetTimingCheckCopy(NetScope*scope, NetNet*source, NetNet*dest)
      : NetBUFZ(scope, scope->local_symbol(), 1, false)
      {
            connect(pin(1), source->pin(0));
            connect(pin(0), dest->pin(0));
      }
      NetNet* timing_source() const override { return transport_source; }
      NetNet*transport_source = nullptr;
};

// A part-to-vector connection drives just this declared bit. Other bits
// may have independent timing-check copies or ordinary net drivers.
class NetTimingCheckBitCopy : public NetPartSelect {
public:
      NetTimingCheckBitCopy(NetNet*source, NetNet*dest, unsigned bit,
                            NetNet*terminal)
      : NetPartSelect(dest, bit, 1, NetPartSelect::PV),
        raw_source(source), scalar_terminal(terminal)
      {
            connect(pin(0), terminal->pin(0));
      }
      NetNet*const raw_source;
      NetNet*const scalar_terminal;
};

static NetNet* timing_check_bit_terminal(Design*des, NetScope*scope, NetNet*source,
                                        const name_component_t&term, const LineInfo&loc,
                                        const char*kind)
{
      NetNet*dest = scope->find_signal(term.name);
      long index;
      std::unique_ptr<NetExpr> expr;
      if (term.index.size() == 1 && term.index.front().sel == index_component_t::SEL_BIT)
            expr.reset(elab_and_eval(des, scope, term.index.front().msb, -1, true));
      const auto*constant = dynamic_cast<const NetEConst*>(expr.get());
      if (dest && dest->type() == NetNet::REG) {
            cerr << loc.get_fileline() << ": error: " << kind << " delayed terminal "
                 << term.name << " must be a net, not a variable." << endl;
            des->errors += 1;
            return nullptr;
      }
      if (!dest || dest->packed_dimensions() != 1 ||
          dest->unpacked_dimensions() || (dest->data_type() != IVL_VT_LOGIC &&
          dest->data_type() != IVL_VT_BOOL) || !constant ||
          !constant->value().try_long(index) || !dest->sb_is_valid({}, index)) {
            cerr << loc.get_fileline() << ": error: " << kind
                 << " delayed terminal bit must select an in-range constant bit of a local packed net." << endl;
            des->errors += 1;
            return nullptr;
      }
      unsigned bit = dest->sb_to_idx({}, index);
      for (const Link*link = dest->pin(0).nexus()->first_nlink(); link;
           link = link->next_nlink()) {
            const auto*copy = dynamic_cast<const NetTimingCheckBitCopy*>(link->get_obj());
            if (!copy || link != &copy->pin(1) || copy->base() != bit) continue;
            if (copy->raw_source->pin(0).nexus() == source->pin(0).nexus())
                  return copy->scalar_terminal;
            cerr << loc.get_fileline() << ": error: " << kind << " delayed terminal "
                 << term.name << "[" << index << "] used for different source signals." << endl;
            des->errors += 1;
            return nullptr;
      }
      // Use the same scalar delay driver as a named scalar terminal. The
      // part-to-vector connection carries its delivered value to this bit.
      NetNet*terminal = new NetNet(scope, scope->local_symbol(), NetNet::WIRE,
                                   &netvector_t::scalar_logic);
      terminal->set_line(loc);
      auto*copy = new NetTimingCheckBitCopy(source, dest, bit, terminal);
      copy->set_line(loc);
      des->add_node(copy);
      return terminal;
}

static bool timing_check_copy(Design*des, NetScope*scope, NetNet*source,
                              const pform_name_t*name, const LineInfo&loc,
                              const char*kind, NetNet**transport_terminal = nullptr)
{
      if (!name) return true;
      NetNet*dest;
      if (name->size() == 1 && !name->front().index.empty())
            dest = timing_check_bit_terminal(des, scope, source, name->front(), loc, kind);
      else
            dest = timing_check_signal(des, scope, *name, loc, kind, false, "delayed terminal");
      if (!dest) return false;
      if (dest->type() == NetNet::REG || dest == source) {
            cerr << loc.get_fileline() << ": error: " << kind
                 << " delayed terminal must be a distinct scalar net." << endl;
            des->errors += 1;
            return false;
      }
      for (Link*pin = dest->pin(0).nexus()->first_nlink(); pin;
           pin = pin->next_nlink()) {
            auto*copy = dynamic_cast<NetTimingCheckCopy*>(pin->get_obj());
            if (!copy || pin != &copy->pin(0)) continue;
            if (copy->pin(1).is_linked(source->pin(0))) {
                  if (transport_terminal) {
                        copy->transport_source = source;
                        *transport_terminal = dest;
                  }
                  return true;
            }
            cerr << loc.get_fileline() << ": error: " << kind << " delayed terminal "
                 << *name << " used for different source signals." << endl;
            des->errors += 1;
            return false;
      }
      auto*copy = new NetTimingCheckCopy(scope, source, dest);
      if (transport_terminal) {
            copy->transport_source = source;
            *transport_terminal = dest;
      }
      copy->set_line(loc);
      des->add_node(copy);
      return true;
}

// The raw bit has one scalar timing stream even when several declarations
// name it. A user wire assigned from that bit can be independently forced.
class NetTimingDataBit : public NetPartSelect {
public:
      NetTimingDataBit(NetNet*src, unsigned bit, NetNet*dst)
      : NetPartSelect(src, bit, 1, VP), source(src), value(dst)
      { connect(pin(0), value->pin(0)); }
      NetNet*const source;
      NetNet*const value;
};

static NetNet* timing_data_bit(Design*des, NetScope*scope, NetNet*source,
                              int index, const LineInfo&loc)
{
      unsigned bit = source->sb_to_idx({}, index);
      for (const Link*link = source->pin(0).nexus()->first_nlink(); link;
           link = link->next_nlink()) {
            const auto*select = dynamic_cast<const NetTimingDataBit*>(link->get_obj());
            if (select && select->source == source && select->base() == bit)
                  return select->value;
      }
      NetNet*value = new NetNet(scope, scope->local_symbol(), NetNet::WIRE,
                                &netvector_t::scalar_logic);
      value->set_line(loc);
      auto*select = new NetTimingDataBit(source, bit, value);
      select->set_line(loc);
      des->add_node(select);
      return value;
}

// The scalar source a delayed terminal copies: a scalar signal or, where a
// data bit is allowed, one bit of a data vector.
static NetNet* timing_check_source(Design*des, NetScope*scope, const pform_name_t&name,
                                   const LineInfo&loc, const char*kind,
                                   const char*role, bool allow_bit)
{
      bool selected = false;
      int index = 0;
      NetNet*source = allow_bit
            ? timing_check_data_port(des, scope, name, loc, kind, selected, index)
            : timing_check_signal(des, scope, name, loc, kind, false, role);
      if (selected) source = timing_data_bit(des, scope, source, index, loc);
      return source;
}

// Without specify timing a delayed terminal is an alias of its source. A
// bit-select terminal takes the source the specify path accepts and aliases
// only that bit, never the whole vector.
static void timing_check_alias(Design*des, NetScope*scope, const LineInfo&loc,
                               const char*kind, const char*role, bool allow_bit,
                               const pform_name_t&source_name,
                               const pform_name_t&delayed_name)
{
      if (debug_elaborate) {
            cerr << loc.get_fileline() << ": " << kind << ": Assigning "
                 << source_name << " to " << delayed_name << endl;
      }

      if (delayed_name.size() == 1 && !delayed_name.front().index.empty()) {
            NetNet*source = timing_check_source(des, scope, source_name, loc, kind,
                                                role, allow_bit);
            if (source == nullptr) return;
            NetNet*terminal = timing_check_bit_terminal(des, scope, source,
                                                        delayed_name.front(),
                                                        loc, kind);
            if (terminal) connect(source->pin(0), terminal->pin(0));
            return;
      }

      // A selected source needs a scalar driver. Looking up its name
      // alone would alias the delayed terminal to the entire vector.
      if (allow_bit && source_name.size() == 1 && !source_name.front().index.empty()) {
            NetNet*source = timing_check_source(des, scope, source_name, loc, kind,
                                                role, allow_bit);
            if (source) timing_check_copy(des, scope, source, &delayed_name, loc, kind);
            return;
      }

      NetNet*sig = des->find_signal(scope, source_name);
      if (sig == nullptr) {
            cerr << loc.get_fileline() << ": error: Cannot find: "
                 << source_name << endl;
            des->errors += 1;
            return;
      }

      NetNet*sig_delayed = des->find_signal(scope, delayed_name);
      if (sig_delayed == nullptr) {
            cerr << loc.get_fileline() << ": error: Cannot find: "
                 << delayed_name << endl;
            des->errors += 1;
            return;
      }

      connect(sig->pin(0), sig_delayed->pin(0));
}

// Optional timestamp/timecheck conditions gate two separate operations. A
// skipped declaration must still drive the delayed nets used by the cell.
static void skip_conditioned_timing_check(Design*des, NetScope*scope,
                                          const LineInfo&loc, const char*kind,
                                          const PTimingCheck::event_t&reference,
                                          const pform_name_t*delayed_reference,
                                          const PTimingCheck::event_t&data,
                                          const pform_name_t*delayed_data,
                                          bool allow_data_bit = false)
{
      cerr << loc.get_fileline() << ": warning: " << kind << " timestamp/timecheck"
           << " condition or limit is outside the supported scalar domain; skipping this timing check." << endl;

      auto copy_terminal = [&](const PTimingCheck::event_t&event,
                               const pform_name_t*dest, const char*role, bool allow_bit) {
            if (!dest) return;
            NetNet*source = timing_check_source(des, scope, event.name, loc, kind,
                                                role, allow_bit);
            if (source) timing_check_copy(des, scope, source, dest, loc, kind);
      };
      copy_terminal(reference, delayed_reference, "reference", false);
      copy_terminal(data, delayed_data, "data", allow_data_bit);
}

static bool optional_timing_gate(NetScope*scope, const PExpr*expr, NetTimingGate&gate)
{
      if (!expr) return true;
      if (const auto*number = dynamic_cast<const PENumber*>(expr)) {
            if (number->value().len() != 1) {
                  long value;
                  if (number->value().has_len() || !number->value().try_long(value) ||
                      (value != 0 && value != 1)) return false;
                  gate.literal = value ? '1' : '0';
                  return true;
            }
            switch (number->value().get(0)) {
                case verinum::V0: gate.literal = '0'; break;
                case verinum::V1: gate.literal = '1'; break;
                case verinum::Vx: gate.literal = 'x'; break;
                case verinum::Vz: gate.literal = 'z'; break;
            }
            return true;
      }
      if (!dynamic_cast<const PEIdent*>(expr)) return false;
      NetNet*signal;
      ivl_tchk_cond_t kind;
      if (!timing_check_condition(scope, expr, false, signal, kind)) return false;
      gate.signal = NetERef(signal);
      return true;
}

static bool optional_nonnegative_limit(Design*des, NetScope*scope, PExpr*expr)
{
      std::unique_ptr<NetExpr> e(elab_and_eval(des, scope, expr, -1, true, true));
      if (const auto*r = dynamic_cast<NetECReal*>(e.get())) return r->value().as_double() >= 0;
      if (const auto*b = dynamic_cast<NetEConst*>(e.get()))
            return b->value().is_defined() && b->value().as_double() >= 0;
      return false;
}

void PRecRem::elaborate(Design*des, NetScope*scope) const
{
      if (gn_specify_blocks_flag) {
            NetTimingGate stamp, enable;
            if ((timestamp_cond_ || timecheck_cond_) &&
                (!optional_timing_gate(scope, timestamp_cond_.get(), stamp) ||
                 !optional_timing_gate(scope, timecheck_cond_.get(), enable) ||
                 !optional_nonnegative_limit(des, scope, setup_limit_.get()) ||
                 !optional_nonnegative_limit(des, scope, hold_limit_.get()))) {
                  skip_conditioned_timing_check(des, scope, *this, "$recrem",
                        *reference_event_, delayed_reference_.get(),
                        *data_event_, delayed_data_.get());
                  return;
            }
            int reference_edge, data_edge;
            NetNet*reference_condition, *data_condition;
            ivl_tchk_cond_t reference_condition_kind, data_condition_kind;
            if (!timing_check_event(des, scope, *this, *reference_event_, "$recrem",
                                    "reference", reference_edge, reference_condition,
                                    reference_condition_kind) ||
                !timing_check_event(des, scope, *this, *data_event_, "$recrem",
                                    "data", data_edge, data_condition,
                                    data_condition_kind)) return;
            NetNet*reference = timing_check_signal(des, scope, reference_event_->name,
                                                   *this, "$recrem", false);
            NetNet*data = timing_check_signal(des, scope, data_event_->name,
                                              *this, "$recrem", false, "data");
            NetNet*notifier = notifier_ ? timing_check_signal(des, scope, *notifier_,
                                                             *this, "$recrem", true)
                                        : nullptr;
            if (!reference || !data || (notifier_ && !notifier)) return;
            // The signed path delivers both inputs to the check and the
            // functional cell through its named scalar terminals.
            const bool named_edges = delayed_reference_ && delayed_data_ &&
                  reference_edge && data_edge && !reference_condition && !data_condition;
            double recovery_limit = 0.0, removal_limit = 0.0;
            if (!timing_check_constant(des, scope, setup_limit_.get(), *this,
                                       "$recrem", "recovery limit", recovery_limit, true,
                                       named_edges) ||
                !timing_check_constant(des, scope, hold_limit_.get(), *this,
                                       "$recrem", "removal limit", removal_limit, true,
                                       named_edges)) return;
            std::unique_ptr<NetRecRem> check(new NetRecRem(scope, reference,
                  data, notifier, reference_edge, data_edge, recovery_limit, removal_limit,
                  reference_condition, reference_condition_kind,
                  data_condition, data_condition_kind));
            check->timestamp_gate = stamp;
            check->timecheck_gate = enable;
            const bool use_transport = recovery_limit < 0 || removal_limit < 0 ||
                  (named_edges && reference_edge == 1 && (data_edge == 1 || data_edge == -1) &&
                   !timestamp_cond_ && !timecheck_cond_);
            if (!timing_check_copy(des, scope, reference, delayed_reference_.get(),
                                   *this, "$recrem",
                                   use_transport ? &check->delayed_reference : nullptr) ||
                !timing_check_copy(des, scope, data, delayed_data_.get(),
                                   *this, "$recrem",
                                   use_transport ? &check->delayed_data : nullptr)) return;
            check->set_line(*this);
            scope->add_recrem(std::move(check));
            return;
      }

      // Preserve the historical delayed-terminal copies when specify timing
      // is disabled. They do not create a runtime timing check.

      if (delayed_reference_)
            timing_check_alias(des, scope, *this, "$recrem", "reference", false,
                               reference_event_->name, *delayed_reference_);
      if (delayed_data_)
            timing_check_alias(des, scope, *this, "$recrem", "data", false,
                               data_event_->name, *delayed_data_);
}

void PSetupHold::elaborate(Design*des, NetScope*scope) const
{
      if (gn_specify_blocks_flag) {
            NetTimingGate stamp, enable;
            if ((timestamp_cond_ || timecheck_cond_) &&
                (!optional_timing_gate(scope, timestamp_cond_.get(), stamp) ||
                 !optional_timing_gate(scope, timecheck_cond_.get(), enable) ||
                 !optional_nonnegative_limit(des, scope, setup_limit_.get()) ||
                 !optional_nonnegative_limit(des, scope, hold_limit_.get()))) {
                  skip_conditioned_timing_check(des, scope, *this, "$setuphold",
                        *reference_event_, delayed_reference_.get(),
                        *data_event_, delayed_data_.get(), true);
                  return;
            }
            int reference_edge, data_edge;
            NetNet*reference_condition, *data_condition;
            ivl_tchk_cond_t reference_condition_kind, data_condition_kind;
            if (!timing_check_event(des, scope, *this, *reference_event_, "$setuphold",
                                    "reference", reference_edge, reference_condition,
                                    reference_condition_kind) ||
                !timing_check_event(des, scope, *this, *data_event_, "$setuphold",
                                    "data", data_edge, data_condition,
                                    data_condition_kind)) return;
            NetNet*reference = timing_check_signal(des, scope, reference_event_->name,
                                                   *this, "$setuphold", false);
            bool selected = false;
            int data_index = 0;
            NetNet*data = timing_check_data_port(des, scope, data_event_->name,
                                                 *this, "$setuphold", selected, data_index);
            NetNet*notifier = notifier_ ? timing_check_signal(des, scope, *notifier_,
                                                             *this, "$setuphold", true)
                                        : nullptr;
            if (!reference || !data || (notifier_ && !notifier)) return;
            double setup_limit = 0.0, hold_limit = 0.0;
            const bool unconditional = !reference_condition && !data_condition;
            if (!timing_check_constant(des, scope, setup_limit_.get(), *this,
                                       "$setuphold", "setup limit", setup_limit, true,
                                       unconditional) ||
                !timing_check_constant(des, scope, hold_limit_.get(), *this,
                                       "$setuphold", "hold limit", hold_limit, true, true)) return;
            // Limits round in the cell; pin events can arrive on the finer
            // simulation grid. Recover the negative component of an invalid pair.
            const double scale = std::pow(10.0, scope->time_unit() - scope->time_precision());
            double setup = std::floor(std::fabs(setup_limit) * scale + 0.5);
            const double hold = std::floor(std::fabs(hold_limit) * scale + 0.5);
            // Do not turn an unrepresentable negative magnitude into a valid zero.
            const long double global_scale = std::pow(10.0L, scope->time_precision() - des->get_precision());
            if (hold_limit < 0.0 && hold * global_scale >= std::ldexp(1.0L, 64)) {
                  cerr << get_fileline() << ": error: unrepresentable $setuphold HOLD in "
                       << scope_path(scope) << "." << endl;
                  des->errors += 1;
                  return;
            }
            if (setup_limit < 0.0 && (hold_limit <= 0.0 || setup >= hold)) {
                  cerr << get_fileline() << ": sorry: negative $setuphold setup limit in "
                       << scope_path(scope) << " is not currently supported; using zero." << endl;
                  setup_limit = 0.0;
                  setup = 0.0;
            }
            if (hold_limit < 0.0 && hold != 0 && setup <= hold) {
                  cerr << get_fileline() << ": error: nonpositive $setuphold window in "
                       << scope_path(scope) << "; using zero for HOLD." << endl;
                  hold_limit = 0.0;
            } else if (hold_limit < 0.0 && (reference_condition || data_condition) &&
                       (!reference_edge || !data_edge)) {
                  cerr << get_fileline() << ": sorry: negative $setuphold hold limit in "
                       << scope_path(scope) << " is not currently supported; using zero." << endl;
                  hold_limit = 0.0;
            }
            if ((setup == 0 && (hold == 0 || hold_limit == 0.0)) ||
                (hold_limit < 0.0 && hold != 0 && setup - hold == 1 &&
                 scope->time_precision() == des->get_precision())) {
                  cerr << get_fileline() << ": warning: $setuphold window in "
                       << scope_path(scope) << " contains no simulation tick; "
                       << "these limits cannot trigger a violation." << endl;
            }
            NetNet*raw = selected ? timing_data_bit(des, scope, data, data_index, *this) : data;
            std::unique_ptr<NetSetupHold> check(new NetSetupHold(scope, reference,
                  raw, notifier, reference_edge, data_edge, setup_limit, hold_limit,
                  reference_condition, reference_condition_kind,
                  data_condition, data_condition_kind));
            if (!timing_check_copy(des, scope, reference, delayed_reference_.get(),
                                   *this, "$setuphold", &check->delayed_reference) ||
                !timing_check_copy(des, scope, raw, delayed_data_.get(),
                                   *this, "$setuphold", &check->delayed_data)) return;
            if (selected) {
                  check->data_vector = NetERef(data);
                  check->data_index = data_index;
            }
            check->timestamp_gate = stamp;
            check->timecheck_gate = enable;
            check->set_line(*this);
            scope->add_setuphold(std::move(check));
            return;
      }

      // Preserve the historical delayed-terminal copies when specify timing
      // is disabled. They do not create a runtime timing check.

      if (delayed_reference_)
            timing_check_alias(des, scope, *this, "$setuphold", "reference", false,
                               reference_event_->name, *delayed_reference_);
      if (delayed_data_)
            timing_check_alias(des, scope, *this, "$setuphold", "data", true,
                               data_event_->name, *delayed_data_);
}

static void elaborate_functions(Design*des, NetScope*scope,
				const map<perm_string,PFunction*>&funcs)
{
      typedef map<perm_string,PFunction*>::const_iterator mfunc_it_t;
      for (mfunc_it_t cur = funcs.begin()
		 ; cur != funcs.end() ; ++ cur ) {

	    hname_t use_name ( (*cur).first );
	    NetScope*fscope = scope->child(use_name);
	    ivl_assert(*(*cur).second, fscope);
	    (*cur).second->elaborate(des, fscope);
      }
}

static void elaborate_tasks(Design*des, NetScope*scope,
			    const map<perm_string,PTask*>&tasks)
{
      typedef map<perm_string,PTask*>::const_iterator mtask_it_t;
      for (mtask_it_t cur = tasks.begin()
		 ; cur != tasks.end() ; ++ cur ) {

	    hname_t use_name ( (*cur).first );
	    NetScope*tscope = scope->child(use_name);
	    ivl_assert(*(*cur).second, tscope);
	    (*cur).second->elaborate(des, tscope);
      }
}

static void elaborate_class(Design*des, netclass_t*use_class, PClass*p_class)
{
      use_class->elaborate(des, p_class);

      if (use_class->test_for_missing_initializers()) {
	    cerr << p_class->get_fileline() << ": error: "
		 << "Const properties of class " << use_class->get_name()
		 << " are missing initialization." << endl;
	    des->errors += 1;
      }
}

static void elaborate_classes(Design*des, NetScope*scope,
			      const map<perm_string,PClass*>&classes)
{
      for (map<perm_string,PClass*>::const_iterator cur = classes.begin()
		 ; cur != classes.end() ; ++ cur) {
	    netclass_t*use_class = scope->find_class(des, cur->second->pscope_name());
	    if (use_class->is_template())
		  continue;
	    elaborate_class(des, use_class, cur->second);
      }
}

bool PPackage::elaborate(Design*des, NetScope*scope) const
{
      bool result_flag = true;

	// Elaborate function methods, and...
      elaborate_functions(des, scope, funcs);

	// Elaborate task methods.
      elaborate_tasks(des, scope, tasks);

	// Elaborate class definitions.
      elaborate_classes(des, scope, classes);

	// Elaborate the variable initialization statements, making a
	// single initial process out of them.
      result_flag &= elaborate_var_inits_(des, scope);

      return result_flag;
}

/*
 * When a module is instantiated, it creates the scope then uses this
 * method to elaborate the contents of the module.
 */

bool Module::elaborate(Design*des, NetScope*scope) const
{
      bool result_flag = true;

	// Elaborate the elaboration tasks.
      for (const auto et : elab_tasks) {
	    result_flag &= et->elaborate_elab(des, scope);
	      // Only elaborate until a fatal elab task.
	    if (!result_flag) break;
      }

	// If there are no fatal elab tasks then elaborate the rest.
      if (result_flag) {
	      // Elaborate within the generate blocks.
	    for (const auto cur : generate_schemes) cur->elaborate(des, scope);

	      // Elaborate functions.
	    elaborate_functions(des, scope, funcs);

	      // Elaborate the task definitions. This is done before the
	      // behaviors so that task calls may reference these, and after
	      // the signals so that the tasks can reference them.
	    elaborate_tasks(des, scope, tasks);

	      // Elaborate class definitions.
	    elaborate_classes(des, scope, classes);

	      // Get all the gates of the module and elaborate them by
	      // connecting them to the signals. The gate may be simple or
	      // complex.
	    const list<PGate*>&gl = get_gates();

	    for (const auto gt : gl) gt->elaborate(des, scope);

	      // Elaborate the variable initialization statements, making a
	      // single initial process out of them.
	    result_flag &= elaborate_var_inits_(des, scope);

	      // Elaborate the behaviors, making processes out of them. This
	      // involves scanning the PProcess* list, creating a NetProcTop
	      // for each process.
	    result_flag &= elaborate_behaviors_(des, scope);

	      // Elaborate the specify paths of the module.
	    for (const auto sp : specify_paths) sp->elaborate(des, scope);

	      // Elaborate the timing checks of the module.
	    for (const auto tc : timing_checks) tc->elaborate(des, scope);
      }

      return result_flag;
}

/*
 * Elaborating a netclass_t means elaborating the PFunction and PTask
 * objects that it contains. The scopes and signals have already been
 * elaborated in the class of the netclass_t scope, so we can get the
 * child scope for each definition and use that for the context of the
 * function.
 */
/*
 * Compare the type of an argument or return value of a virtual method
 * with the one in the method that it overrides. Class return values may
 * be covariant, in which case the override returns a derived class.
 */
static bool virtual_types_match(ivl_type_t base, ivl_type_t over, bool covariant)
{
      if (base == 0 || over == 0)
	    return base == over;
      if (base->base_type() != over->base_type())
	    return false;
      switch (base->base_type()) {
	  case IVL_VT_CLASS:
	    return covariant ? base->type_compatible(over) : base == over;
	  case IVL_VT_BOOL:
	  case IVL_VT_LOGIC:
	    return base->type_equivalent(over);
	  default:
	    return true;
      }
}

static const NetBaseDef*method_def(const NetScope*method)
{
      if (method->type() == NetScope::FUNC)
	    return method->func_def();
      return method->task_def();
}

static const char*virtual_mismatch(NetScope*over, NetScope*root)
{
      if (over->type() != root->type())
	    return "a function and a task";

      const NetBaseDef*odef = method_def(over);
      const NetBaseDef*rdef = method_def(root);
      if (odef == 0 || rdef == 0)
	    return 0;

      if (odef->port_count() != rdef->port_count())
	    return "a different number of arguments";

	// Port 0 is the implicit "this" argument.
      for (unsigned idx = 1 ; idx < odef->port_count() ; idx += 1) {
	    const NetNet*op = odef->port(idx);
	    const NetNet*rp = rdef->port(idx);
	    if (op->port_type() != rp->port_type())
		  return "a different argument direction";
	    if (op->unpacked_dimensions() != rp->unpacked_dimensions()
		|| !virtual_types_match(rp->net_type(), op->net_type(), false))
		  return "a different argument type";
      }

      if (over->type() == NetScope::FUNC) {
	    const NetNet*ores = over->find_signal(over->basename());
	    const NetNet*rres = root->find_signal(root->basename());
	    if ((ores == 0) != (rres == 0))
		  return "a different return type";
	    if (ores && !virtual_types_match(rres->net_type(), ores->net_type(), true))
		  return "a different return type";
      }

      return 0;
}

/*
 * The definition of an extern method must use the same types as the
 * prototype in the class (IEEE1800-2017 8.24). Pform has already
 * checked the number, names and directions of the ports. Types are
 * compared after elaboration so that typedefs and spelled-out types
 * match. A queue and a dynamic array are equivalent types, so the base
 * types are compared as well.
 */
static bool extern_types_match(ivl_type_t a, ivl_type_t b)
{
      return a->base_type() == b->base_type() && a->type_equivalent(b);
}

static void check_extern_types(Design*des, NetScope*class_scope,
			       const perm_string&cname, perm_string name,
			       const PClass::extern_method_t&proto)
{
      if (!proto.defined) return;

      NetScope*method = class_scope->child(hname_t(name));
      if (method == nullptr) return;

      const string where = proto.get_fileline();
      const char*what = proto.is_task? "task" : "function";

      if (proto.ports) {
	    for (const auto&port : *proto.ports) {
		  const NetNet*sig = method->find_signal(port.port->basename());
		  if (sig == 0)
			continue;
		  netranges_t unpacked;
		  ivl_type_t ptype = port.port->elaborate_port_type(des, class_scope,
								    unpacked);
		  if (ptype == 0)
			continue;
		  if (unpacked == sig->unpacked_dims()
		      && extern_types_match(ptype, sig->net_type()))
			continue;
		  cerr << proto.def.get_fileline() << ": error: Port '"
		       << port.port->basename() << "' of extern " << what
		       << " '" << cname << "::" << name
		       << "' has a different type than in the prototype at "
		       << where << "." << endl;
		  des->errors += 1;
	    }
      }

      if (proto.is_task || method->is_constructor()) return;

      ivl_type_t rtype;
      if (proto.ret_type == 0)
	    rtype = new netvector_t(IVL_VT_LOGIC);
      else if (dynamic_cast<const struct void_type_t*> (proto.ret_type))
	    rtype = 0;
      else
	    rtype = proto.ret_type->elaborate_type(des, class_scope);

      const NetNet*ret = method->find_signal(name);
      if ((rtype == 0) != (ret == 0)
	  || (ret && !extern_types_match(rtype, ret->net_type()))) {
	    cerr << proto.def.get_fileline() << ": error: Return type of "
		 << "extern function '" << cname << "::" << name
		 << "' differs from the prototype at " << where << "."
		 << endl;
	    des->errors += 1;
      }
}

void netclass_t::elaborate(Design*des, PClass*p_class)
{
      if (! p_class->type->initialize_static.empty()) {
	    const std::vector<Statement*>&stmt_list = p_class->type->initialize_static;
	    NetBlock*stmt = new NetBlock(NetBlock::SEQU, 0);
	    for (size_t idx = 0 ; idx < stmt_list.size() ; idx += 1) {
		  NetProc*tmp = stmt_list[idx]->elaborate(des, class_scope_);
		  if (tmp == 0) continue;
		  stmt->append(tmp);
	    }
	    NetProcTop*top = new NetProcTop(class_scope_, IVL_PR_INITIAL, stmt);
	    top->set_line(*p_class);
	      // A specialization of a parameterized class is elaborated
	      // after the rest of the design. Still initialize its static
	      // properties before the other processes run.
	    if (generic_)
		  des->add_process_first(top);
	    else
		  des->add_process(top);
      }

      for (map<perm_string,PFunction*>::iterator cur = p_class->funcs.begin()
		 ; cur != p_class->funcs.end() ; ++ cur) {
	    if (debug_elaborate) {
		  cerr << cur->second->get_fileline() << ": netclass_t::elaborate: "
		       << "Elaborate class " << scope_path(class_scope_)
		       << " function method " << cur->first << endl;
	    }

	    NetScope*scope = class_scope_->child( hname_t(cur->first) );
	    ivl_assert(*cur->second, scope);
	    cur->second->elaborate(des, scope);
      }

      for (map<perm_string,PTask*>::iterator cur = p_class->tasks.begin()
		 ; cur != p_class->tasks.end() ; ++ cur) {
	    if (debug_elaborate) {
		  cerr << cur->second->get_fileline() << ": netclass_t::elaborate: "
		       << "Elaborate class " << scope_path(class_scope_)
		       << " task method " << cur->first << endl;
	    }

	    NetScope*scope = class_scope_->child( hname_t(cur->first) );
	    ivl_assert(*cur->second, scope);
	    cur->second->elaborate(des, scope);
      }

      for (const auto&cur : p_class->externs)
	    check_extern_types(des, class_scope_, p_class->pscope_name(),
			       cur.first, cur.second);

	// Check that each override of a virtual method has the same
	// signature as the virtual method that it overrides.
      std::vector<perm_string> names;
      for (map<perm_string,PFunction*>::iterator cur = p_class->funcs.begin()
		 ; cur != p_class->funcs.end() ; ++ cur)
	    names.push_back(cur->first);
      for (map<perm_string,PTask*>::iterator cur = p_class->tasks.begin()
		 ; cur != p_class->tasks.end() ; ++ cur)
	    names.push_back(cur->first);

      for (perm_string name : names) {
	    NetScope*method = class_scope_->child( hname_t(name) );
	    NetScope*root = virtual_root(method);
	    if (root == 0 || root == method)
		  continue;

	    // The code that passes the arguments of a virtual method on
	    // to an override does not copy unpacked arrays.
	    const NetBaseDef*def = method_def(method);
	    for (unsigned idx = 0 ; def && idx < def->port_count() ; idx += 1) {
		  if (def->port(idx)->unpacked_dimensions() == 0)
			continue;
		  cerr << method->get_fileline() << ": sorry: Method `"
		       << method->basename() << "` of class " << name_
		       << " is virtual and has an unpacked array argument." << endl;
		  des->errors += 1;
		  break;
	    }

	    if (const char*what = virtual_mismatch(method, root)) {
		  cerr << method->get_fileline() << ": error: Method `"
		       << method->basename() << "` of class " << name_
		       << " overrides a virtual method but has " << what
		       << "." << endl;
		  cerr << root->get_fileline() << ":      : "
		       << "The virtual method is declared here." << endl;
		  des->errors += 1;
	    }
      }
}

bool PGenerate::elaborate(Design*des, NetScope*container) const
{
      if (directly_nested)
	    return elaborate_direct_(des, container);

      bool flag = true;

      if (debug_elaborate) {
	    cerr << get_fileline() << ": PGenerate::elaborate: "
		  "generate " << scheme_type
		 << " elaborating in scope " << scope_path(container)
		 << "." << endl;
	    cerr << get_fileline() << ": PGenerate::elaborate: "
		  "generate scope_name=" << scope_name
		 << ", id_number=" << id_number << endl;
      }

	// Handle the special case that this is a CASE scheme. In this
	// case the PGenerate itself does not have the generated
	// item. Look instead for the case ITEM that has a scope
	// generated for it.
      if (scheme_type == PGenerate::GS_CASE) {

	    typedef list<PGenerate*>::const_iterator generate_it_t;
	    for (generate_it_t cur = generate_schemes.begin()
		       ; cur != generate_schemes.end() ; ++ cur ) {
		  const PGenerate*item = *cur;
		  if (item->directly_nested || !item->scope_list_.empty()) {
			flag &= item->elaborate(des, container);
		  }
	    }
	    return flag;
      }

      typedef list<NetScope*>::const_iterator scope_list_it_t;
      for (scope_list_it_t cur = scope_list_.begin()
		 ; cur != scope_list_.end() ; ++ cur ) {

	    NetScope*scope = *cur;
	      // Check that this scope is one that is contained in the
	      // container that the caller passed in.
	    if (scope->parent() != container)
		  continue;

	      // If this was an unnamed generate block, replace its
	      // temporary name with a name generated using the naming
	      // scheme defined in the Verilog-2005 standard.
	    const char*name = scope_name.str();
	    if (name[0] == '$') {

		  if (!scope->auto_name("genblk", '0', name + 4)) {
			cerr << get_fileline() << ": warning: Couldn't build"
			     << " unique name for unnamed generate block"
			     << " - using internal name " << name << endl;
		  }
	    }
	    if (debug_elaborate)
		  cerr << get_fileline() << ": debug: Elaborate in "
		       << "scope " << scope_path(scope) << endl;

	    flag = elaborate_(des, scope) && flag;
      }

      return flag;
}

bool PGenerate::elaborate_direct_(Design*des, NetScope*container) const
{
      bool flag = true;

      if (debug_elaborate) {
	    cerr << get_fileline() << ": debug: "
		 << "Direct nesting elaborate in scope "
		 << scope_path(container)
		 << ", scheme_type=" << scheme_type << endl;
      }

	// Elaborate for a direct nested generated scheme knows
	// that there are only sub_schemes to be elaborated.  There
	// should be exactly 1 active generate scheme, search for it
	// using this loop.
      typedef list<PGenerate*>::const_iterator generate_it_t;
      for (generate_it_t cur = generate_schemes.begin()
		 ; cur != generate_schemes.end() ; ++ cur ) {
	    PGenerate*item = *cur;
	    if (debug_elaborate) {
		  cerr << get_fileline() << ": PGenerate::elaborate_direct_: "
		       << "item->scope_name=" << item->scope_name
		       << ", item->scheme_type=" << item->scheme_type
		       << ", item->directly_nested=" << item->directly_nested
		       << ", item->scope_list_.size()=" << item->scope_list_.size()
		       << "." << endl;
	    }

	      // Special case: If this is a case generate scheme, then
	      // the PGenerate object (item) does not actually
	      // contain anything. Instead scan the case items, which
	      // are listed as sub-schemes of the item.
	    if (item->scheme_type == PGenerate::GS_CASE) {
		  for (generate_it_t icur = item->generate_schemes.begin()
			     ; icur != item->generate_schemes.end() ; ++ icur ) {
			const PGenerate*case_item = *icur;
			if (case_item->directly_nested || !case_item->scope_list_.empty()) {
			      flag &= case_item->elaborate(des, container);
			}
		  }
	    } else {
		  if (item->directly_nested || !item->scope_list_.empty()) {
			  // Found the item, and it is direct nested.
			flag &= item->elaborate(des, container);
		  }
	    }
      }
      return flag;
}

bool PGenerate::elaborate_(Design*des, NetScope*scope) const
{
      bool result_flag = true;

	// Elaborate the elaboration tasks.
      for (const auto et : elab_tasks) {
	    result_flag &= et->elaborate_elab(des, scope);
	      // Only elaborate until a fatal elab task.
	    if (!result_flag) break;
      }

	// If there are no fatal elab tasks then elaborate the rest.
      if (result_flag) {
	    elaborate_functions(des, scope, funcs);
	    elaborate_tasks(des, scope, tasks);
	    elaborate_classes(des, scope, classes);

	    for (const auto gt : gates) gt->elaborate(des, scope);

	    result_flag &= elaborate_var_inits_(des, scope);

	    for (const auto bh : behaviors) bh->elaborate(des, scope);

	    for (const auto gs : generate_schemes) gs->elaborate(des, scope);
      }

      return result_flag;
}

bool PScope::elaborate_behaviors_(Design*des, NetScope*scope) const
{
      bool result_flag = true;

	// Elaborate the behaviors, making processes out of them. This
	// involves scanning the PProcess* list, creating a NetProcTop
	// for each process.
      for (list<PProcess*>::const_iterator st = behaviors.begin()
		 ; st != behaviors.end() ; ++ st ) {

	    result_flag &= (*st)->elaborate(des, scope);
      }

      for (list<AProcess*>::const_iterator st = analog_behaviors.begin()
		 ; st != analog_behaviors.end() ; ++ st ) {

	    result_flag &= (*st)->elaborate(des, scope);
      }

      return result_flag;
}

bool LexicalScope::elaborate_var_inits_(Design*des, NetScope*scope) const
{
      if (var_inits.size() == 0)
	    return true;

      NetProc*proc = 0;
      if (var_inits.size() == 1) {
	    proc = var_inits[0]->elaborate(des, scope);
      } else {
	    NetBlock*blk = new NetBlock(NetBlock::SEQU, 0);
	    bool flag = true;
	    for (unsigned idx = 0; idx < var_inits.size(); idx += 1) {
		  NetProc*tmp = var_inits[idx]->elaborate(des, scope);
		  if (tmp)
			blk->append(tmp);
		  else
			flag = false;
	    }
	    if (flag) proc = blk;
      }
      if (proc == 0)
	    return false;

      NetProcTop*top = new NetProcTop(scope, IVL_PR_INITIAL, proc);
      if (const LineInfo*li = dynamic_cast<const LineInfo*>(this)) {
	    top->set_line(*li);
      }
      if (gn_system_verilog()) {
	    top->attribute(perm_string::literal("_ivl_schedule_init"),
			   verinum(1));
      }
      des->add_process(top);

      scope->set_var_init(proc);

      return true;
}

class elaborate_package_t : public elaborator_work_item_t {
    public:
      elaborate_package_t(Design*d, NetScope*scope, PPackage*p)
      : elaborator_work_item_t(d), scope_(scope), package_(p)
      { }

      ~elaborate_package_t() override { }

      virtual void elaborate_runrun() override
      {
	    if (! package_->elaborate_scope(des, scope_))
		  des->errors += 1;
      }

    private:
      NetScope*scope_;
      PPackage*package_;
};

class elaborate_root_scope_t : public elaborator_work_item_t {
    public:
      elaborate_root_scope_t(Design*des__, NetScope*scope, Module*rmod)
      : elaborator_work_item_t(des__), scope_(scope), rmod_(rmod)
      { }

      ~elaborate_root_scope_t() override { }

      virtual void elaborate_runrun() override
      {
	    Module::replace_t root_repl;
	    for (list<Module::named_expr_t>::iterator cur = Module::user_defparms.begin()
		       ; cur != Module::user_defparms.end() ; ++ cur ) {

		  pform_name_t tmp_name = cur->first;
		  if (peek_head_name(tmp_name) != scope_->basename())
			continue;

		  tmp_name.pop_front();
		  if (tmp_name.size() != 1)
			continue;

		  root_repl[peek_head_name(tmp_name)] = cur->second;
	    }

	    if (! rmod_->elaborate_scope(des, scope_, root_repl))
		  des->errors += 1;
      }

    private:
      NetScope*scope_;
      Module*rmod_;
};

class top_defparams : public elaborator_work_item_t {
    public:
      explicit top_defparams(Design*des__)
      : elaborator_work_item_t(des__)
      { }

      ~top_defparams() override { }

      virtual void elaborate_runrun() override
      {
	    if (debug_scopes) {
		  cerr << "debug: top_defparams::elaborate_runrun()" << endl;
	    }
	      // This method recurses through the scopes, looking for
	      // defparam assignments to apply to the parameters in the
	      // various scopes. This needs to be done after all the scopes
	      // and basic parameters are taken care of because the defparam
	      // can assign to a parameter declared *after* it.
	    des->run_defparams();

	      // At this point, all parameter overrides are done. Scan the
	      // scopes and evaluate the parameters all the way down to
	      // constants.
	    des->evaluate_parameters();

	    if (debug_scopes) {
		  cerr << "debug: top_defparams::elaborate_runrun() done" << endl;
	    }
      }
};

class later_defparams : public elaborator_work_item_t {
    public:
      explicit later_defparams(Design*des__)
      : elaborator_work_item_t(des__)
      { }

      ~later_defparams() override { }

      virtual void elaborate_runrun() override
      {
	    if (debug_scopes) {
		  cerr << "debug: later_defparams::elaborate_runrun()" << endl;
	    }

	    list<NetScope*>tmp_list;
	    for (set<NetScope*>::iterator cur = des->defparams_later.begin()
		       ; cur != des->defparams_later.end() ; ++ cur )
		  tmp_list.push_back(*cur);

	    des->defparams_later.clear();

	    while (! tmp_list.empty()) {
		  NetScope*cur = tmp_list.front();
		  tmp_list.pop_front();
		  cur->run_defparams_later(des);
	    }

	      // The overridden parameters will be evaluated later in
	      // a top_defparams work item.

	    if (debug_scopes) {
		  cerr << "debuf: later_defparams::elaborate_runrun() done" << endl;
	    }
      }
};

static ostream& operator<< (ostream&o, ivl_process_type_t t)
{
      switch (t) {
	case IVL_PR_ALWAYS:
	    o << "always";
	    break;
	case IVL_PR_ALWAYS_COMB:
	    o << "always_comb";
	    break;
	case IVL_PR_ALWAYS_FF:
	    o << "always_ff";
	    break;
	case IVL_PR_ALWAYS_LATCH:
	    o << "always_latch";
	    break;
	case IVL_PR_INITIAL:
	    o << "initial";
	    break;
	case IVL_PR_FINAL:
	    o << "final";
	    break;
      }
      return o;
}

/*
 * If this statement waits for members of virtual interfaces and then
 * runs a statement, return that statement.
 */
static const NetProc* vif_wait_statement(const NetProc*proc)
{
      const NetBlock*blk = dynamic_cast<const NetBlock*>(proc);
      if (!blk || blk->type() != NetBlock::SEQU)
	    return nullptr;
      const NetSTask*task = dynamic_cast<const NetSTask*>(blk->proc_first());
      if (!task || strcmp(task->name(), "$ivl_vif$wait") != 0)
	    return nullptr;
      const NetProc*next = blk->proc_next(task);
      if (!next || blk->proc_next(next))
	    return nullptr;
      return next;
}

bool Design::check_proc_delay() const
{
      bool result = false;

      for (const NetProcTop*pr = procs_ ;  pr ;  pr = pr->next_) {
	      /* If this is an always process and we have no or zero delay then
	       * a runtime infinite loop will happen. If we possibly have some
	       * delay then print a warning that an infinite loop is possible.
	       */
	    if (pr->type() == IVL_PR_ALWAYS) {
		  DelayType dly_type = pr->statement()->delay_type();

		  if (dly_type == NO_DELAY || dly_type == ZERO_DELAY) {
			cerr << pr->get_fileline() << ": error: always "
			        "process does not have any delay." << endl;
			cerr << pr->get_fileline() << ":      : A runtime "
			        "infinite loop will occur." << endl;
			result = true;

		  } else if (dly_type == POSSIBLE_DELAY && warn_inf_loop) {
			cerr << pr->get_fileline() << ": warning: always "
			        "process may not have any delay." << endl;
			cerr << pr->get_fileline() << ":        : A runtime "
			     << "infinite loop may be possible." << endl;
		  }
	    }

	      // The always_comb/ff/latch processes have special delay rules
	      // that need to be checked.
	    if ((pr->type() == IVL_PR_ALWAYS_COMB) ||
	        (pr->type() == IVL_PR_ALWAYS_FF) ||
	        (pr->type() == IVL_PR_ALWAYS_LATCH)) {
		  const NetEvWait *wait = dynamic_cast<const NetEvWait*> (pr->statement());
		  const NetProc *vif_stmt = (pr->type() == IVL_PR_ALWAYS_FF)
			? vif_wait_statement(pr->statement()) : nullptr;
		  if (vif_stmt) {
			if (vif_stmt->delay_type(true) != NO_DELAY) {
			      cerr << pr->get_fileline() << ": error: there must "
			              "only be a single event control and no "
			              "blocking delays in an always_ff process."
			           << endl;
			      result = true;
			}
		  } else if (! wait) {
			  // The always_comb/latch processes have an event
			  // control added automatically by the compiler.
			ivl_assert(*pr, pr->type() == IVL_PR_ALWAYS_FF);
			cerr << pr->get_fileline() << ": error: the first "
			        "statement of an always_ff process must be "
			        "an event control statement." << endl;
			result = true;
		  } else if (wait->statement()->delay_type(true) != NO_DELAY) {
			cerr << pr->get_fileline() << ": error: there must ";

			if (pr->type() == IVL_PR_ALWAYS_FF) {
			      cerr << "only be a single event control and "
			              "no blocking delays in an always_ff "
			              "process.";
			} else {
			      cerr << "be no event controls or blocking "
			              "delays in an " << pr->type()
			           << " process.";
			}
			cerr << endl;
			result = true;
		  }

		  if ((pr->type() != IVL_PR_ALWAYS_FF) &&
		      (wait->nevents() == 0)) {
			if (pr->type() == IVL_PR_ALWAYS_LATCH) {
			      cerr << pr->get_fileline() << ": error: "
			              "always_latch process has no event "
			              "control." << endl;
			      result = true;
			} else {
			      ivl_assert(*pr, pr->type() == IVL_PR_ALWAYS_COMB);
			      cerr << pr->get_fileline() << ": warning: "
			              "always_comb process has no "
			              "sensitivities." << endl;
			}
		  }
	    }

	        /* If this is a final block it must not have a delay,
		   but this should have been caught by the statement
		   elaboration, so maybe this should be an internal
		   error? */
	    if (pr->type() == IVL_PR_FINAL) {
		  DelayType dly_type = pr->statement()->delay_type();

		  if (dly_type != NO_DELAY) {
			cerr << pr->get_fileline() << ": error: final"
			     << " statement contains a delay." << endl;
			result = true;
		  }
	    }
      }

      return result;
}

static void print_nexus_name(const Nexus*nex)
{
      for (const Link*cur = nex->first_nlink(); cur; cur = cur->next_nlink()) {
	    if (cur->get_dir() != Link::OUTPUT) continue;
	    const NetPins*obj = cur->get_obj();
	      // For a NetNet (signal) just use the name.
	    if (const NetNet*net = dynamic_cast<const NetNet*>(obj)) {
		  cerr << net->name();
		  return;
	      // For a NetPartSelect calculate the name.
	    } else if (const NetPartSelect*ps = dynamic_cast<const NetPartSelect*>(obj)) {
		  ivl_assert(*ps, ps->pin_count() >= 2);
		  ivl_assert(*ps, ps->pin(1).get_dir() == Link::INPUT);
		  ivl_assert(*ps, ps->pin(1).is_linked());
		  print_nexus_name(ps->pin(1).nexus());
		  cerr << "[]";
		  return;
	      // For a NetUReduce calculate the name.
	    } else if (const NetUReduce*reduce = dynamic_cast<const NetUReduce*>(obj)) {
		  ivl_assert(*reduce, reduce->pin_count() == 2);
		  ivl_assert(*reduce, reduce->pin(1).get_dir() == Link::INPUT);
		  ivl_assert(*reduce, reduce->pin(1).is_linked());
		  switch (reduce->type()) {
		    case NetUReduce::AND:
			cerr << "&";
			break;
		    case NetUReduce::OR:
			cerr << "|";
			break;
		    case NetUReduce::XOR:
			cerr << "^";
			break;
		    case NetUReduce::NAND:
			cerr << "~&";
			break;
		    case NetUReduce::NOR:
			cerr << "~|";
			break;
		    case NetUReduce::XNOR:
			cerr << "~^";
			break;
		    case NetUReduce::NONE:
			ivl_assert(*reduce, 0);
		  }
		  print_nexus_name(reduce->pin(1).nexus());
		  return;
	    } else if (const NetLogic*logic = dynamic_cast<const NetLogic*>(obj)) {
		  ivl_assert(*logic, logic->pin_count() >= 2);
		  ivl_assert(*logic, logic->pin(1).get_dir() == Link::INPUT);
		  ivl_assert(*logic, logic->pin(1).is_linked());
		  switch (logic->type()) {
		    case NetLogic::NOT:
			cerr << "~";
			break;
		    default:
			  // The other operators should never be used here,
			  // so just return the nexus name.
			cerr << nex->name();
			return;
		  }
		  print_nexus_name(logic->pin(1).nexus());
		  return;
	    }
	// Use the following to find the type of anything that may be missing:
	//    cerr << "(" << typeid(*obj).name() << ") ";
      }
	// Otherwise just use the nexus name so somthing is printed.
      cerr << nex->name();
}

static void print_event_probe_name(const NetEvProbe *prb)
{
      ivl_assert(*prb, prb->pin_count() == 1);
      ivl_assert(*prb, prb->pin(0).get_dir() == Link::INPUT);
      ivl_assert(*prb, prb->pin(0).is_linked());
      print_nexus_name(prb->pin(0).nexus());
}

static void check_event_probe_width(const LineInfo *info, const NetEvProbe *prb)
{
      ivl_assert(*prb, prb->pin_count() == 1);
      ivl_assert(*prb, prb->pin(0).get_dir() == Link::INPUT);
      ivl_assert(*prb, prb->pin(0).is_linked());
      if (prb->edge() == NetEvProbe::ANYEDGE) return;
      if (prb->pin(0).nexus()->vector_width() > 1) {
	    cerr << info->get_fileline() << " warning: Synthesis wants "
                    "the sensitivity list expressions for '";
	    switch (prb->edge()) {
	      case NetEvProbe::POSEDGE:
		  cerr << "posedge ";
		  break;
	      case NetEvProbe::NEGEDGE:
		  cerr << "negedge ";
		  break;
	      default:
		  break;
	    }
	    print_nexus_name(prb->pin(0).nexus());
	    cerr << "' to be a single bit." << endl;
      }
}

static void check_ff_sensitivity(const NetProc* statement)
{
      const NetEvWait *evwt = dynamic_cast<const NetEvWait*> (statement);
	// We have already checked for and reported if the first statmemnt is
	// not a wait.
      if (! evwt) return;

      for (unsigned cevt = 0; cevt < evwt->nevents(); cevt += 1) {
	    const NetEvent *evt = evwt->event(cevt);
	    for (unsigned cprb = 0; cprb < evt->nprobe(); cprb += 1) {
		  const NetEvProbe *prb = evt->probe(cprb);
		  check_event_probe_width(evwt, prb);
		  if (prb->edge() == NetEvProbe::ANYEDGE) {
			cerr << evwt->get_fileline() << " warning: Synthesis "
			        "requires the sensitivity list of an "
			        "always_ff process to only be edge "
			        "sensitive. ";
			print_event_probe_name(prb);
			cerr  << " is missing a pos/negedge." << endl;
		  }
	    }
      }
}

/*
 * Check to see if the always_* processes only contain synthesizable
 * constructs.
 */
bool Design::check_proc_synth() const
{
      bool result = false;
      for (const NetProcTop*pr = procs_ ;  pr ;  pr = pr->next_) {
	    if ((pr->type() == IVL_PR_ALWAYS_COMB) ||
	        (pr->type() == IVL_PR_ALWAYS_FF) ||
	        (pr->type() == IVL_PR_ALWAYS_LATCH)) {
		  result |= pr->statement()->check_synth(pr->type(),
		                                         pr->scope());
		  if (pr->type() == IVL_PR_ALWAYS_FF) {
			check_ff_sensitivity(pr->statement());
		  }
	    }
      }
      return result;
}

/*
 * Check whether all design elements have an explicit timescale or all
 * design elements use the default timescale. If a mixture of explicit
 * and default timescales is found, a warning message is output. Note
 * that we only need to check the top level design elements - nested
 * design elements will always inherit the timescale from their parent
 * if they don't have any local timescale declarations.
 *
 * NOTE: Strictly speaking, this should be an error for SystemVerilog
 * (1800-2012 section 3.14.2).
 */
static void check_timescales(bool&some_explicit, bool&some_implicit,
			     const PScope*scope)
{
      if (scope->time_unit_is_default)
	    some_implicit = true;
      else
	    some_explicit = true;
      if (scope->time_prec_is_default)
	    some_implicit = true;
      else
	    some_explicit = true;
}

static void check_timescales()
{
      bool some_explicit = false;
      bool some_implicit = false;
      map<perm_string,Module*>::iterator mod;
      for (mod = pform_modules.begin(); mod != pform_modules.end(); ++mod) {
	    const Module*mp = (*mod).second;
	    check_timescales(some_explicit, some_implicit, mp);
	    if (some_explicit && some_implicit)
		  break;
      }
      vector<PPackage*>::iterator pkg;
      if (gn_system_verilog() && !(some_explicit && some_implicit)) {
	    for (pkg = pform_packages.begin(); pkg != pform_packages.end(); ++pkg) {
		  const PPackage*pp = *pkg;
		  check_timescales(some_explicit, some_implicit, pp);
		  if (some_explicit && some_implicit)
			break;
	    }
      }
      if (gn_system_verilog() && !(some_explicit && some_implicit)) {
	    for (pkg = pform_units.begin(); pkg != pform_units.end(); ++pkg) {
		  const PPackage*pp = *pkg;
		    // We don't need a timescale if the compilation unit
		    // contains no items outside a design element.
		  if (pp->parameters.empty() &&
		      pp->wires.empty() &&
		      pp->tasks.empty() &&
		      pp->funcs.empty() &&
		      pp->classes.empty())
			continue;

		  check_timescales(some_explicit, some_implicit, pp);
		  if (some_explicit && some_implicit)
			break;
	    }
      }

      if (!(some_explicit && some_implicit))
	    return;

      if (gn_system_verilog()) {
	    cerr << "warning: "
		 << "Some design elements have no explicit time unit and/or"
		 << endl;
	    cerr << "       : "
		 << "time precision. This may cause confusing timing results."
		 << endl;
	    cerr << "       : "
		 << "Affected design elements are:"
		 << endl;
      } else {
	    cerr << "warning: "
		 << "Some modules have no timescale. This may cause"
		 << endl;
	    cerr << "       : "
		 << "confusing timing results.	Affected modules are:"
		 << endl;
      }

      for (mod = pform_modules.begin(); mod != pform_modules.end(); ++mod) {
	    const Module*mp = (*mod).second;
	    if (mp->has_explicit_timescale())
		  continue;
	    cerr << "       :   -- module " << (*mod).first
		 << " declared here: " << mp->get_fileline() << endl;
      }

      if (!gn_system_verilog())
	    return;

      for (pkg = pform_packages.begin(); pkg != pform_packages.end(); ++pkg) {
	    const PPackage*pp = *pkg;
	    if (pp->has_explicit_timescale())
		  continue;
	    cerr << "       :   -- package " << pp->pscope_name()
		 << " declared here: " << pp->get_fileline() << endl;
      }

      for (pkg = pform_units.begin(); pkg != pform_units.end(); ++pkg) {
	    const PPackage*pp = *pkg;
	    if (pp->has_explicit_timescale())
		  continue;

	    if (pp->parameters.empty() &&
		pp->wires.empty() &&
		pp->tasks.empty() &&
		pp->funcs.empty() &&
		pp->classes.empty())
		  continue;

	    cerr << "       :   -- compilation unit";
	    if (pform_units.size() > 1) {
		  cerr << " from: " << pp->get_file();
	    }
	    cerr << endl;
      }
}

/*
 * This function is the root of all elaboration. The input is the list
 * of root module names. The function locates the Module definitions
 * for each root, does the whole elaboration sequence, and fills in
 * the resulting Design.
 */

struct pack_elem {
      PPackage*pack;
      NetScope*scope;
};

struct root_elem {
      Module *mod;
      NetScope *scope;
};

Design* elaborate(list<perm_string>roots)
{
      unsigned npackages = pform_packages.size();
      if (gn_system_verilog())
	    npackages += pform_units.size();

      vector<struct root_elem> root_elems(roots.size());
      vector<struct pack_elem> pack_elems(npackages);
      map<LexicalScope*,NetScope*> unit_scopes;
      bool rc = true;
      unsigned i = 0;

	// This is the output design. I fill it in as I scan the root
	// module and elaborate what I find.
      Design*des = new Design;

	// Elaborate the compilation unit scopes. From here on, these are
	// treated as an additional set of packages.
      if (gn_system_verilog()) {
	    for (vector<PPackage*>::iterator pkg = pform_units.begin()
		       ; pkg != pform_units.end() ; ++pkg) {
		  PPackage*unit = *pkg;
		  NetScope*scope = des->make_package_scope(unit->pscope_name(), 0, true);
		  scope->set_line(unit);
		  scope->add_imports(&unit->explicit_imports);
		  set_scope_timescale(des, scope, unit);

		  elaborator_work_item_t*es = new elaborate_package_t(des, scope, unit);
		  des->elaboration_work_list.push_back(es);

		  pack_elems[i].pack = unit;
		  pack_elems[i].scope = scope;
		  i += 1;

		  unit_scopes[unit] = scope;
	    }
      }

	// Elaborate the packages. Package elaboration is simpler
	// because there are fewer sub-scopes involved. Note that
	// in SystemVerilog, packages are not allowed to refer to
	// the compilation unit scope, but the VHDL preprocessor
	// assumes they can.
      for (vector<PPackage*>::iterator pkg = pform_packages.begin()
		 ; pkg != pform_packages.end() ; ++pkg) {
	    PPackage*pack = *pkg;
	    NetScope*unit_scope = unit_scopes[pack->parent_scope()];
	    NetScope*scope = des->make_package_scope(pack->pscope_name(), unit_scope, false);
	    scope->set_line(pack);
	    scope->add_imports(&pack->explicit_imports);
	    set_scope_timescale(des, scope, pack);

	    elaborator_work_item_t*es = new elaborate_package_t(des, scope, pack);
	    des->elaboration_work_list.push_back(es);

	    pack_elems[i].pack = pack;
	    pack_elems[i].scope = scope;
	    i += 1;
      }

	// Scan the root modules by name, and elaborate their scopes.
      i = 0;
      for (list<perm_string>::const_iterator root = roots.begin()
		 ; root != roots.end() ; ++ root ) {

	      // Look for the root module in the list.
	    map<perm_string,Module*>::const_iterator mod = pform_modules.find(*root);
	    if (mod == pform_modules.end()) {
		  cerr << "error: Unable to find the root module \""
		       << (*root) << "\" in the Verilog source." << endl;
		  cerr << "     : Perhaps ``-s " << (*root)
		       << "'' is incorrect?" << endl;
		  des->errors++;
		  continue;
	    }

	      // Get the module definition for this root instance.
	    Module *rmod = (*mod).second;

	      // Get the compilation unit scope for this module.
	    NetScope*unit_scope = unit_scopes[rmod->parent_scope()];

	      // Make the root scope. This makes a NetScope object and
	      // pushes it into the list of root scopes in the Design.
	    NetScope*scope = des->make_root_scope(*root, unit_scope,
						  rmod->program_block,
						  rmod->is_interface);

	      // Collect some basic properties of this scope from the
	      // Module definition.
	    scope->set_line(rmod);
	    scope->add_imports(&rmod->explicit_imports);
	    set_scope_timescale(des, scope, rmod);

	      // Save this scope, along with its definition, in the
	      // "root_elems" list for later passes.
	    root_elems[i].mod = rmod;
	    root_elems[i].scope = scope;
	    i += 1;

	      // Arrange for these scopes to be elaborated as root
	      // scopes. Create an "elaborate_root_scope" object to
	      // contain the work item, and append it to the scope
	      // elaborations work list.
	    elaborator_work_item_t*es = new elaborate_root_scope_t(des, scope, rmod);
	    des->elaboration_work_list.push_back(es);
      }

	// Run the work list of scope elaborations until the list is
	// empty. This list is initially populated above where the
	// initial root scopes are primed.
      while (! des->elaboration_work_list.empty()) {
	      // Push a work item to process the defparams of any scopes
	      // that are elaborated during this pass. For the first pass
	      // this will be all the root scopes. For subsequent passes
	      // it will be any scopes created during the previous pass
	      // by a generate construct or instance array.
	    des->elaboration_work_list.push_back(new top_defparams(des));

	      // Transfer the queue to a temporary queue.
	    list<elaborator_work_item_t*> cur_queue;
	    std::swap(cur_queue, des->elaboration_work_list);

	      // Run from the temporary queue. If the temporary queue
	      // items create new work queue items, they will show up
	      // in the elaboration_work_list and then we get to run
	      // through them in the next pass.
	    while (! cur_queue.empty()) {
		  elaborator_work_item_t*tmp = cur_queue.front();
		  cur_queue.pop_front();
		  tmp->elaborate_runrun();
		  delete tmp;
	    }

	    if (! des->elaboration_work_list.empty()) {
		  des->elaboration_work_list.push_back(new later_defparams(des));
	    }
      }

      if (debug_elaborate) {
	    cerr << "<toplevel>: elaborate: "
		 << "elaboration work list done. Start processing residual defparams." << endl;
      }

	// Look for residual defparams (that point to a non-existent
	// scope) and clean them out.
      des->residual_defparams();

	// Errors already? Probably missing root modules. Just give up
	// now and return nothing.
      if (des->errors > 0)
	    return des;

	// Now we have the full design, check for timescale inconsistencies.
      if (warn_timescale)
	    check_timescales();

      if (debug_elaborate) {
	    cerr << "<toplevel>: elaborate: "
		 << "Start calling Package elaborate_sig methods." << endl;
      }

	// With the parameters evaluated down to constants, we have
	// what we need to elaborate signals and memories. This pass
	// creates all the NetNet and NetMemory objects for declared
	// objects.
      for (i = 0; i < pack_elems.size(); i += 1) {
	    const PPackage*pack = pack_elems[i].pack;
	    NetScope*scope= pack_elems[i].scope;

	    if (! pack->elaborate_sig(des, scope)) {
		  if (debug_elaborate) {
			cerr << "<toplevel>" << ": debug: " << pack->pscope_name()
			     << ": elaborate_sig failed!!!" << endl;
		  }
		  delete des;
		  return 0;
	    }
      }

      if (debug_elaborate) {
	    cerr << "<toplevel>: elaborate: "
		 << "Start calling $root elaborate_sig methods." << endl;
      }

      if (debug_elaborate) {
	    cerr << "<toplevel>: elaborate: "
		 << "Start calling root module elaborate_sig methods." << endl;
      }

      for (i = 0; i < root_elems.size(); i++) {
	    const Module *rmod = root_elems[i].mod;
	    NetScope *scope = root_elems[i].scope;
	    scope->set_num_ports( rmod->port_count() );

	    if (debug_elaborate) {
		  cerr << "<toplevel>" << ": debug: " << rmod->mod_name()
		       << ": port elaboration root "
		       << rmod->port_count() << " ports" << endl;
	    }

	    if (! rmod->elaborate_sig(des, scope)) {
		  if (debug_elaborate) {
			cerr << "<toplevel>" << ": debug: " << rmod->mod_name()
			     << ": elaborate_sig failed!!!" << endl;
		  }
		  delete des;
		  return 0;
	    }

	      // Some of the generators need to have the ports correctly
	      // defined for the root modules. This code does that.
	    for (unsigned idx = 0; idx < rmod->port_count(); idx += 1) {
		  vector<PEIdent*> mport = rmod->get_port(idx);
                  unsigned int prt_vector_width = 0;
                  const NetNet*formal = nullptr;
                  PortType::Enum ptype = PortType::PIMPLICIT;
		  for (unsigned pin = 0; pin < mport.size(); pin += 1) {
			  // This really does more than we need and adds extra
			  // stuff to the design that should be cleaned later.
			const NetNet *netnet = mport[pin]->elaborate_subport(des, scope);
                        if (mport.size() == 1) formal = netnet;
			if (netnet != 0) {
			  // Elaboration may actually fail with
			  // erroneous input source
                          prt_vector_width += netnet->vector_width() * netnet->pin_count();
                          ptype = PortType::merged(netnet->port_type(), ptype);
			}
		  }
                  if (debug_elaborate) {
                           cerr << "<toplevel>" << ": debug: " << rmod->mod_name()
                                << ": adding module port "
                                << rmod->get_port_name(idx) << endl;
                     }
		  scope->add_module_port_info(idx, rmod->get_port_name(idx), ptype, prt_vector_width, formal);
	    }
      }

	// Elaborate the signals of the class specializations made so
	// far. The signals of specializations made after this point
	// are elaborated when the specialization is made.
      des->class_specializations_sig_done = true;
      while (! des->class_specializations_sig.empty()) {
	    netclass_t*use_class = des->class_specializations_sig.front();
	    des->class_specializations_sig.pop_front();
	    use_class->elaborate_sig(des, use_class->pclass());
      }

	// Now that the structure and parameters are taken care of,
	// run through the pform again and generate the full netlist.

      for (i = 0; i < pack_elems.size(); i += 1) {
	    const PPackage*pkg = pack_elems[i].pack;
	    NetScope*scope = pack_elems[i].scope;
	    rc &= pkg->elaborate(des, scope);
      }

      for (i = 0; i < root_elems.size(); i++) {
	    const Module *rmod = root_elems[i].mod;
	    NetScope *scope = root_elems[i].scope;
	    rc &= rmod->elaborate(des, scope);
      }

	// Elaborating a class specialization may make more of them.
      while (! des->class_specializations_elab.empty()) {
	    netclass_t*use_class = des->class_specializations_elab.front();
	    des->class_specializations_elab.pop_front();
	    elaborate_class(des, use_class, use_class->pclass());
      }

      if (rc == false) {
	    delete des;
	    return 0;
      }

	// Now that everything is fully elaborated verify that we do
	// not have an always block with no delay (an infinite loop),
        // or a final block with a delay.
      bool has_failure = des->check_proc_delay();

	// Check to see if the always_comb/ff/latch processes only have
	// synthesizable constructs
      has_failure |= des->check_proc_synth();

      if (debug_elaborate) {
               cerr << "<toplevel>" << ": debug: "
                    << " finishing with "
                    <<  des->find_root_scopes().size() << " root scopes " << endl;
         }

      if (has_failure) {
	    delete des;
	    des = 0;
      }

      return des;
}
