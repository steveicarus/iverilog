/*
 * Copyright (c) 2012-2025 Picture Elements, Inc.
 *    Stephen Williams (steve@icarus.com)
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

# include  "compile.h"
# include  "vpi_priv.h"
# include  "schedule.h"
# include  "vvp_cobject.h"
# include  "vvp_darray.h"
# include  "vvp_net_sig.h"
# include  "config.h"
#ifdef CHECK_WITH_VALGRIND
# include  "vvp_cleanup.h"
#endif
# include  <cassert>
# include  <cstdlib>
# include  <iostream>

using namespace std;

__vpiCobjectVar::__vpiCobjectVar(__vpiScope*sc, const char*na, vvp_net_t*ne)
: __vpiBaseVar(sc, na, ne)
{
}

int __vpiCobjectVar::get_type_code(void) const
{ return vpiClassVar; }

int __vpiCobjectVar::vpi_get(int code)
{
      switch (code) {
	case vpiLineNo:
	    return 0;  // Not implemented for now!

	case vpiSize:
	    return 64;

	case vpiConstType:
	    return vpiNullConst;

	case vpiSigned:
	    return 0;

	case vpiAutomatic:
	    return 0;

#if defined(CHECK_WITH_VALGRIND) || defined(BR916_STOPGAP_FIX)
	case _vpiFromThr:
	    return _vpiNoThr;
#endif

	default:
	    fprintf(stderr, "vvp error: get %d not supported "
	                    "by vpiClassVar\n", code);
	    assert(0);
	    return 0;
      }
}

void __vpiCobjectVar::vpi_get_value(p_vpi_value val)
{
// FIXME: We need to get the assigned object address if one is assigned.
//fprintf(stderr, "HERE: %p\n", get_net());
      static const size_t RBUF_USE_SIZE = 64 + 1;
      char*rbuf = static_cast<char *>(need_result_buf(RBUF_USE_SIZE, RBUF_VAL));

      switch (val->format) {
	case vpiObjTypeVal:
	    val->format = vpiStringVal;
	    // fall through
	case vpiBinStrVal:
	case vpiDecStrVal:
	case vpiOctStrVal:
	case vpiHexStrVal:
	case vpiStringVal:
	    snprintf(rbuf, RBUF_USE_SIZE, "    null");
	    val->value.str = rbuf;
	    break;

	case vpiScalarVal:
	    val->value.scalar = vpi0;
	    break;

	case vpiIntVal:
	    val->value.integer = 0;
	    break;

	case vpiVectorVal:
	    val->value.vector = static_cast<p_vpi_vecval>
	                        (need_result_buf(2*sizeof(s_vpi_vecval),
	                                         RBUF_VAL));
	    for (unsigned idx = 0; idx < 2; idx += 1) {
		  val->value.vector[idx].aval = 0;
		  val->value.vector[idx].bval = 0;
	    }
	    break;

	case vpiRealVal:
	    val->value.real = 0.0;
	    break;

	default:
	    fprintf(stderr, "vvp error: format %d not supported "
	                    "by vpiClassVar\n", (int)val->format);
	    val->format = vpiSuppressVal;
	    break;
      }
}

vpiHandle vpip_make_cobject_var(const char*name, vvp_net_t*net)
{
      __vpiScope*scope = vpip_peek_current_scope();
      const char*use_name = name ? vpip_name_string(name) : NULL;

      __vpiCobjectVar*obj = new __vpiCobjectVar(scope, use_name, net);

      return obj;
}

__vpiPropertyRef::__vpiPropertyRef(__vpiScope*scope, unsigned pidx,
				   const char*type)
: class_net_(nullptr), scope_(scope), pidx_(pidx), signed_(false), width_(1)
{
      if (*type == 's') {
	    signed_ = true;
	    type += 1;
      }
      kind_ = *type;
      if (kind_ == 'b' || kind_ == 'L')
	    width_ = strtoul(type+1, nullptr, 10);
      else
	    assert(kind_ == 'r' || kind_ == 'S');
}

/*
 * The class variable can be automatic, such as the "this" of a method, so
 * there is only an object while a thread is running the call.
 */
vvp_cobject*__vpiPropertyRef::get_object_() const
{
      if (!vpip_current_vthread)
	    return nullptr;

      const vvp_fun_signal_object*fun
	    = dynamic_cast<vvp_fun_signal_object*>(class_net_->fun);
      assert(fun);
      vvp_object_t obj = fun->get_object();
      return obj.peek<vvp_cobject>();
}

int __vpiPropertyRef::get_type_code(void) const
{
      switch (kind_) {
	  case 'r':
	    return vpiRealVar;
	  case 'S':
	    return vpiStringVar;
	  case 'b':
	    return vpiBitVar;
	  default:
	    return vpiReg;
      }
}

int __vpiPropertyRef::vpi_get(int code)
{
      unsigned size = width_;
      if (kind_ == 'S') {
	    vvp_cobject*cobj = get_object_();
	    size = cobj ? cobj->get_string(pidx_).size() : 0;
      }

      switch (code) {
	  case vpiSize:
	    return size;
	  case vpiSigned:
	    return signed_ || kind_ == 'r';
	  case vpiAutomatic:
	    return 1;
	  case vpiLeftRange:
	    return kind_ == 'S' ? 0 : size - 1;
	  case vpiRightRange:
	    return kind_ == 'S' ? size - 1 : 0;
#if defined(CHECK_WITH_VALGRIND) || defined(BR916_STOPGAP_FIX)
	  case _vpiFromThr:
	    return _vpiVThr;
#endif
	  default:
	    return 0;
      }
}

char*__vpiPropertyRef::vpi_get_str(int code)
{
      if (code == vpiFile)  // Not implemented for now!
	    return simple_set_rbuf_str(file_names[0]);

      return generic_get_str(code, scope_, "property", NULL);
}

vpiHandle __vpiPropertyRef::vpi_handle(int code)
{
      switch (code) {
	  case vpiScope:
	    return scope_;
	  case vpiModule:
	    return vpip_module(scope_);
	  default:
	    return nullptr;
      }
}

void __vpiPropertyRef::vpi_get_value(p_vpi_value val)
{
      vvp_cobject*cobj = get_object_();
      if (!cobj) {
	    val->format = vpiSuppressVal;
	    return;
      }

      switch (kind_) {
	  case 'r':
	    vpip_real_get_value(cobj->get_real(pidx_), val);
	    break;
	  case 'S':
	    vpip_string_get_value(cobj->get_string(pidx_), val);
	    break;
	  default: {
		vvp_vector4_t vec4;
		cobj->get_vec4(pidx_, vec4);
		vpip_vec4_get_value(vec4, width_, signed_, val);
		break;
	  }
      }
}

vpiHandle __vpiPropertyRef::vpi_put_value(p_vpi_value val, int)
{
      vvp_cobject*cobj = get_object_();
      if (!cobj) {
	    cerr << file_names[vpip_cur_task->file_idx] << ":"
		 << vpip_cur_task->lineno << ": Error: " << vpip_cur_task->defn->info.tfname
		 << " writes to a property of a null object." << endl;
	    schedule_stop(0);
	    return nullptr;
      }

      switch (kind_) {
	  case 'r':
	    cobj->set_real(pidx_, real_from_vpi_value(val));
	    break;
	  case 'S':
	    switch (val->format) {
		case vpiStringVal:
		case vpiBinStrVal:
		case vpiOctStrVal:
		case vpiDecStrVal:
		case vpiHexStrVal:
		  cobj->set_string(pidx_, val->value.str);
		  break;
		default:
		  cerr << file_names[vpip_cur_task->file_idx] << ":"
		       << vpip_cur_task->lineno << ": Error: "
		       << vpip_cur_task->defn->info.tfname
		       << " can not write a number to a string property."
		       << endl;
		  schedule_stop(0);
		  break;
	    }
	    break;
	  default:
	    cobj->set_vec4(pidx_, vec4_from_vpi_value(val, width_));
	    break;
      }
      return nullptr;
}

vpiHandle vpip_make_property_ref(char*class_label, unsigned prop_idx,
				 char*type)
{
      __vpiPropertyRef*obj = new __vpiPropertyRef(vpip_peek_current_scope(),
						  prop_idx, type);
      functor_ref_lookup(&obj->class_net_, class_label);
      delete[]type;
      return obj;
}

#ifdef CHECK_WITH_VALGRIND
void class_delete(vpiHandle item)
{
      __vpiCobjectVar*obj = dynamic_cast<__vpiCobjectVar*>(item);
      delete obj;
}
#endif
