/*
 * Copyright (c) 2001-2026 Stephen Williams (steve@icarus.com)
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


# include  "config.h"
# include  "delay.h"
# include  "tchk.h"
# include <algorithm>
# include <map>
# include <set>
# include <string>
# include <cmath>
# include  "arith.h"
# include  "compile.h"
# include  "event.h"
# include  "logic.h"
# include  "resolv.h"
# include  "udp.h"
# include  "class_type.h"
# include  "symbols.h"
# include  "codes.h"
# include  "schedule.h"
# include  "vpi_priv.h"
# include  "parse_misc.h"
# include  "statistics.h"
# include  "schedule.h"
# include  <iostream>
# include  <list>
# include  <utility>
# include  <cstdlib>
# include  <cstring>
# include  <cassert>

#ifdef __MINGW32__
#include <windows.h>
#endif

# include  "ivl_alloc.h"

unsigned compile_errors = 0;

/*
 * The opcode table lists all the code mnemonics, along with their
 * opcode and operand types. The table must be sorted lexicographically
 * by mnemonic string: compile_code() uses bsearch() on this array.
 * If the order is wrong, lookup fails and the assembler reports
 * "Invalid opcode" for otherwise valid instructions (e.g. class
 * property queue ops must sort among all %delete*, %qpop*, %store*
 * names, not grouped by feature).
 * The opcode_compare function is a helper for that lookup.
 */

enum operand_e {
	/* Place holder for unused operand */
      OA_NONE,
	/* The operand is a number, an immediate unsigned integer */
      OA_NUMBER,
	/* The operand is a pointer to an array. */
      OA_ARR_PTR,
	/* The operand is a thread bit index or short integer */
      OA_BIT1,
      OA_BIT2,
	/* The operand is a pointer to code space */
      OA_CODE_PTR,
      OA_CODE_PTR2,
	/* The operand is a variable or net pointer */
      OA_FUNC_PTR,
	/* The operand is a second functor pointer */
      OA_FUNC_PTR2,
	/* The operand is a vector signal functor pointer where we
	   only need a reference to the output filter. */
      OA_VEC4_PTR,
	/* The operand is a waitable event functor. */
      OA_WAIT_PTR,
	/* The operand is a VPI handle */
      OA_VPI_PTR,
	/* String */
      OA_STRING
};

struct opcode_table_s {
      const char*mnemonic;
      vvp_code_fun opcode;

      unsigned argc;
      enum operand_e argt[OPERAND_MAX];
};

static const struct opcode_table_s opcode_table[] = {
      { "%abs/wr", of_ABS_WR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%add",    of_ADD,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%add/wr", of_ADD_WR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%addi",   of_ADDI,   3,  {OA_BIT1,     OA_BIT2,     OA_NUMBER} },
      { "%alloc",  of_ALLOC,  1,  {OA_VPI_PTR,  OA_NONE,     OA_NONE} },
      { "%and",    of_AND,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%and/r",  of_ANDR,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%array/reverse", of_ARRAY_REVERSE, 1, {OA_ARR_PTR, OA_NONE, OA_NONE} },
      { "%array/shuffle", of_ARRAY_SHUFFLE, 1, {OA_ARR_PTR, OA_NONE, OA_NONE} },
      { "%array/sort", of_ARRAY_SORT, 2, {OA_ARR_PTR, OA_BIT1, OA_NONE} },
      { "%array/sort/key", of_ARRAY_SORT_KEY, 2, {OA_ARR_PTR, OA_BIT1, OA_NONE} },
      { "%assign/ar",of_ASSIGN_AR,2,{OA_ARR_PTR,OA_BIT1,     OA_NONE} },
      { "%assign/ar/d",of_ASSIGN_ARD,2,{OA_ARR_PTR,OA_BIT1,  OA_NONE} },
      { "%assign/ar/e",of_ASSIGN_ARE,1,{OA_ARR_PTR,OA_NONE,  OA_NONE} },
      { "%assign/obj",  of_ASSIGN_OBJ, 2,{OA_FUNC_PTR,OA_BIT1, OA_NONE} },
      { "%assign/obj/d",of_ASSIGN_OBJD,2,{OA_FUNC_PTR,OA_BIT1, OA_NONE} },
      { "%assign/obj/e",of_ASSIGN_OBJE,1,{OA_FUNC_PTR,OA_NONE, OA_NONE} },
      { "%assign/vec4",      of_ASSIGN_VEC4,       2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%assign/vec4/a/d",  of_ASSIGN_VEC4_A_D,   3, {OA_ARR_PTR,  OA_BIT1, OA_BIT2} },
      { "%assign/vec4/a/e",  of_ASSIGN_VEC4_A_E,   2, {OA_ARR_PTR,  OA_BIT1, OA_NONE} },
      { "%assign/vec4/d",    of_ASSIGN_VEC4D,      2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%assign/vec4/e",    of_ASSIGN_VEC4E,      1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%assign/vec4/off/d",of_ASSIGN_VEC4_OFF_D, 3, {OA_FUNC_PTR, OA_BIT1, OA_BIT2} },
      { "%assign/vec4/off/e",of_ASSIGN_VEC4_OFF_E, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%assign/vif", of_ASSIGN_VIF, 3,{OA_STRING,  OA_BIT1, OA_BIT2} },
      { "%assign/wr",  of_ASSIGN_WR, 2,{OA_VPI_PTR, OA_BIT1, OA_NONE} },
      { "%assign/wr/d",of_ASSIGN_WRD,2,{OA_VPI_PTR, OA_BIT1, OA_NONE} },
      { "%assign/wr/e",of_ASSIGN_WRE,1,{OA_VPI_PTR, OA_NONE, OA_NONE} },
      { "%assoc/delete",   of_ASSOC_DELETE,   1,{OA_FUNC_PTR, OA_NONE,      OA_NONE} },
      { "%assoc/iter/str", of_ASSOC_ITER_STR, 2,{OA_FUNC_PTR, OA_BIT1,      OA_NONE} },
      { "%assoc/iter/v",   of_ASSOC_ITER_V,   2,{OA_FUNC_PTR, OA_BIT1,      OA_NONE} },
      { "%assoc/ix/str",   of_ASSOC_IX_STR,   3,{OA_FUNC_PTR, OA_BIT1,      OA_BIT2} },
      { "%assoc/ix/str/w", of_ASSOC_IX_STR_W, 2,{OA_STRING,   OA_FUNC_PTR2, OA_NONE} },
      { "%assoc/ix/v",     of_ASSOC_IX_V,     3,{OA_FUNC_PTR, OA_BIT1,      OA_BIT2} },
      { "%assoc/ix/v/w",   of_ASSOC_IX_V_W,   2,{OA_STRING,   OA_FUNC_PTR2, OA_NONE} },
      { "%assoc/query",    of_ASSOC_QUERY,    2,{OA_FUNC_PTR, OA_BIT1,      OA_NONE} },
      { "%blend",     of_BLEND,     0, {OA_NONE, OA_NONE, OA_NONE} },
      { "%blend/obj", of_BLEND_OBJ, 0, {OA_NONE, OA_NONE, OA_NONE} },
      { "%blend/str", of_BLEND_STR, 0, {OA_NONE, OA_NONE, OA_NONE} },
      { "%blend/wr",  of_BLEND_WR,  0, {OA_NONE, OA_NONE, OA_NONE} },
      { "%breakpoint", of_BREAKPOINT, 0,  {OA_NONE, OA_NONE, OA_NONE} },
      { "%callf/obj",       of_CALLF_OBJ,       2,{OA_CODE_PTR2,OA_VPI_PTR, OA_NONE} },
      { "%callf/real",      of_CALLF_REAL,      2,{OA_CODE_PTR2,OA_VPI_PTR, OA_NONE} },
      { "%callf/str",       of_CALLF_STR,       2,{OA_CODE_PTR2,OA_VPI_PTR, OA_NONE} },
      { "%callf/vec4",      of_CALLF_VEC4,      2,{OA_CODE_PTR2,OA_VPI_PTR, OA_NONE} },
      { "%callf/void",      of_CALLF_VOID,      2,{OA_CODE_PTR2,OA_VPI_PTR, OA_NONE} },
      { "%cassign/link",    of_CASSIGN_LINK,    2,{OA_FUNC_PTR,OA_FUNC_PTR2,OA_NONE} },
      { "%cassign/vec4",    of_CASSIGN_VEC4,    1,{OA_FUNC_PTR,OA_NONE,     OA_NONE} },
      { "%cassign/vec4/off",of_CASSIGN_VEC4_OFF,2,{OA_FUNC_PTR,OA_BIT1,     OA_NONE} },
      { "%cassign/wr",  of_CASSIGN_WR,  1,{OA_FUNC_PTR,OA_NONE,     OA_NONE} },
      { "%cast/class", of_CAST_CLASS, 2, {OA_VPI_PTR,OA_BIT1,OA_NONE} },
      { "%cast/vec2/dar", of_CAST_VEC2_DAR, 1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%cast/vec4/dar", of_CAST_VEC4_DAR, 1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%cast/vec4/str", of_CAST_VEC4_STR, 1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%cast2",   of_CAST2,  0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/e",   of_CMPE,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/ne",  of_CMPNE,  0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/obj", of_CMPOBJ, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/s",   of_CMPS,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/str", of_CMPSTR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/u",   of_CMPU,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/we",  of_CMPWE,  0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/wne", of_CMPWNE, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/wr",  of_CMPWR,  0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/x",   of_CMPX,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmp/z",   of_CMPZ,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%cmpi/e",  of_CMPIE,  3,  {OA_BIT1,     OA_BIT2,     OA_NUMBER} },
      { "%cmpi/ne", of_CMPINE, 3,  {OA_BIT1,     OA_BIT2,     OA_NUMBER} },
      { "%cmpi/s",  of_CMPIS,  3,  {OA_BIT1,     OA_BIT2,     OA_NUMBER} },
      { "%cmpi/u",  of_CMPIU,  3,  {OA_BIT1,     OA_BIT2,     OA_NUMBER} },
      { "%cmpix/ltu", of_CMPIX_LTU, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%cmpix/slt0", of_CMPIX_SLT0, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%concat/str",  of_CONCAT_STR,  0,{OA_NONE,  OA_NONE,  OA_NONE} },
      { "%concat/vec4", of_CONCAT_VEC4, 0,{OA_NONE,  OA_NONE,  OA_NONE} },
      { "%concati/str", of_CONCATI_STR, 1,{OA_STRING,OA_NONE,  OA_NONE} },
      { "%concati/vec4",of_CONCATI_VEC4,3,{OA_BIT1,  OA_BIT2,  OA_NUMBER} },
      { "%cvt/rv",   of_CVT_RV,  0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%cvt/rv/s", of_CVT_RV_S,0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%cvt/sr", of_CVT_SR, 1,  {OA_BIT1,     OA_NONE,     OA_NONE} },
      { "%cvt/ur", of_CVT_UR, 1,  {OA_BIT1,     OA_NONE,     OA_NONE} },
      { "%cvt/vr", of_CVT_VR, 1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%darray/copy", of_DARRAY_COPY, 1, {OA_STRING, OA_NONE, OA_NONE} },
      { "%deassign",of_DEASSIGN,3,{OA_FUNC_PTR, OA_BIT1,     OA_BIT2} },
      { "%deassign/wr",of_DEASSIGN_WR,1,{OA_FUNC_PTR, OA_NONE,     OA_NONE} },
      { "%debug/thr",  of_DEBUG_THR,  1,{OA_STRING,   OA_NONE,     OA_NONE} },
      { "%delay",  of_DELAY,  2,  {OA_BIT1,     OA_BIT2,     OA_NONE} },
      { "%delayx", of_DELAYX, 1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%delete/elem",of_DELETE_ELEM,1,{OA_FUNC_PTR,OA_NONE,OA_NONE} },
      { "%delete/obj",of_DELETE_OBJ,1,{OA_FUNC_PTR,OA_NONE,  OA_NONE} },
      { "%delete/prop/elem", of_DELETE_PROP_ELEM, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%delete/prop/obj",  of_DELETE_PROP_OBJ,  1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%delete/tail",of_DELETE_TAIL,2,{OA_FUNC_PTR,OA_BIT1,OA_NONE} },
      { "%disable",  of_DISABLE, 1, {OA_VPI_PTR,OA_NONE,     OA_NONE} },
      { "%disable/flow", of_DISABLE_FLOW, 1, {OA_VPI_PTR,OA_NONE, OA_NONE} },
      { "%disable/fork",of_DISABLE_FORK,0,{OA_NONE,OA_NONE,  OA_NONE} },
      { "%dispatch/virt", of_DISPATCH_VIRT, 1, {OA_VPI_PTR,OA_NONE, OA_NONE} },
      { "%div",      of_DIV,     0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%div/s",    of_DIV_S,   0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%div/wr",   of_DIV_WR,  0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%dup/obj",  of_DUP_OBJ, 0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%dup/real", of_DUP_REAL,0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%dup/str",  of_DUP_STR, 0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%dup/vec4", of_DUP_VEC4,0, {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%end",    of_END,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%evctl",  of_EVCTL,  2,  {OA_WAIT_PTR, OA_BIT1,     OA_NONE} },
      { "%evctl/c",of_EVCTLC, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%evctl/i",of_EVCTLI, 2,  {OA_WAIT_PTR, OA_BIT1,     OA_NONE} },
      { "%evctl/s",of_EVCTLS, 2,  {OA_WAIT_PTR, OA_BIT1,     OA_NONE} },
      { "%event",    of_EVENT,    1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%event/nb", of_EVENT_NB, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%event/obj",of_EVENT_OBJ,1, {OA_NUMBER,   OA_NONE, OA_NONE} },
      { "%event/vif",of_EVENT_VIF,3, {OA_STRING,   OA_BIT1, OA_BIT2} },
      { "%flag_get/vec4", of_FLAG_GET_VEC4, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%flag_inv",      of_FLAG_INV,      1, {OA_BIT1,   OA_NONE, OA_NONE} },
      { "%flag_mov",      of_FLAG_MOV,      2, {OA_BIT1,   OA_BIT2, OA_NONE} },
      { "%flag_or",       of_FLAG_OR,       2, {OA_BIT1,   OA_BIT2, OA_NONE} },
      { "%flag_set/imm",  of_FLAG_SET_IMM,  2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%flag_set/vec4", of_FLAG_SET_VEC4, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%force/link",    of_FORCE_LINK,2,{OA_FUNC_PTR, OA_FUNC_PTR2, OA_NONE} },
      { "%force/vec4",    of_FORCE_VEC4,    1,{OA_FUNC_PTR, OA_NONE,      OA_NONE} },
      { "%force/vec4/off",of_FORCE_VEC4_OFF,2,{OA_FUNC_PTR, OA_BIT1,      OA_NONE} },
      { "%force/vec4/off/d",of_FORCE_VEC4_OFF_D,3,{OA_FUNC_PTR, OA_BIT1,  OA_BIT2} },
      { "%force/wr",      of_FORCE_WR,      1,{OA_FUNC_PTR, OA_NONE,      OA_NONE} },
      { "%fork",   of_FORK,   2,  {OA_CODE_PTR2,OA_VPI_PTR,  OA_NONE} },
      { "%fork/parallel", of_FORK_PARALLEL, 2, {OA_CODE_PTR2,OA_VPI_PTR,OA_NONE} },
      { "%free",   of_FREE,   1,  {OA_VPI_PTR,  OA_NONE,     OA_NONE} },
      { "%getc",   of_GETC,   1,  {OA_BIT1,     OA_NONE,     OA_NONE} },
      { "%if/check", of_IF_CHECK, 3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%if/report", of_IF_REPORT, 3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%inv",    of_INV,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%ix/add", of_IX_ADD, 3,  {OA_NUMBER,   OA_BIT1,     OA_BIT2} },
      { "%ix/getv",of_IX_GETV,2,  {OA_BIT1,     OA_VEC4_PTR, OA_NONE} },
      { "%ix/getv/s",of_IX_GETV_S,2, {OA_BIT1,   OA_VEC4_PTR, OA_NONE} },
      { "%ix/load",of_IX_LOAD,3,  {OA_NUMBER,   OA_BIT1,     OA_BIT2} },
      { "%ix/mov", of_IX_MOV, 2,  {OA_BIT1,     OA_BIT2,     OA_NONE} },
      { "%ix/mul", of_IX_MUL, 3,  {OA_NUMBER,   OA_BIT1,     OA_BIT2} },
      { "%ix/sub", of_IX_SUB, 3,  {OA_NUMBER,   OA_BIT1,     OA_BIT2} },
      { "%ix/vec4",  of_IX_VEC4,  1,  {OA_NUMBER,   OA_NONE, OA_NONE} },
      { "%ix/vec4/s",of_IX_VEC4_S,1,  {OA_NUMBER,   OA_NONE, OA_NONE} },
      { "%jmp",    of_JMP,    1,  {OA_CODE_PTR, OA_NONE,     OA_NONE} },
      { "%jmp/0",  of_JMP0,   2,  {OA_CODE_PTR, OA_BIT1,     OA_NONE} },
      { "%jmp/0xz",of_JMP0XZ, 2,  {OA_CODE_PTR, OA_BIT1,     OA_NONE} },
      { "%jmp/1",  of_JMP1,   2,  {OA_CODE_PTR, OA_BIT1,     OA_NONE} },
      { "%jmp/1xz",of_JMP1XZ, 2,  {OA_CODE_PTR, OA_BIT1,     OA_NONE} },
      { "%jmp/flow",of_JMP_FLOW,2,{OA_CODE_PTR2,OA_VPI_PTR,  OA_NONE} },
      { "%join",   of_JOIN,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%join/detach",of_JOIN_DETACH,1,{OA_NUMBER,OA_NONE,  OA_NONE} },
      { "%load/ar",of_LOAD_AR,2,  {OA_ARR_PTR,  OA_BIT1,     OA_NONE} },
      { "%load/dar/obj",of_LOAD_DAR_OBJ,  1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%load/dar/r",  of_LOAD_DAR_R,    1, {OA_FUNC_PTR, OA_NONE, OA_NONE}},
      { "%load/dar/str",of_LOAD_DAR_STR,  1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%load/dar/vec4",of_LOAD_DAR_VEC4,1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%load/obj",   of_LOAD_OBJ,  1,{OA_FUNC_PTR,OA_NONE, OA_NONE} },
      { "%load/obja",  of_LOAD_OBJA, 2,{OA_ARR_PTR, OA_BIT1, OA_NONE} },
      { "%load/prop/dar/r", of_LOAD_PROP_DAR_R, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%load/prop/dar/str", of_LOAD_PROP_DAR_STR, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%load/prop/dar/vec4", of_LOAD_PROP_DAR_VEC4, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%load/real",  of_LOAD_REAL, 1,{OA_VPI_PTR, OA_NONE, OA_NONE} },
      { "%load/str",   of_LOAD_STR,  1,{OA_FUNC_PTR,OA_NONE, OA_NONE} },
      { "%load/stra",  of_LOAD_STRA, 2,{OA_ARR_PTR, OA_BIT1, OA_NONE} },
      { "%load/vec4",  of_LOAD_VEC4, 1,{OA_VEC4_PTR,OA_NONE,  OA_NONE} },
      { "%load/vec4a", of_LOAD_VEC4A,2,{OA_ARR_PTR, OA_BIT1, OA_NONE} },
      { "%load/vif",   of_LOAD_VIF,  3,{OA_STRING,  OA_BIT1, OA_BIT2} },
      { "%max/wr", of_MAX_WR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%min/wr", of_MIN_WR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%mod",    of_MOD,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%mod/s",  of_MOD_S,  0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%mod/wr", of_MOD_WR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%mul",    of_MUL,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%mul/wr", of_MUL_WR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%muli",   of_MULI,   3,  {OA_BIT1,     OA_BIT2,     OA_NUMBER} },
      { "%nand",   of_NAND,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%nand/r", of_NANDR,  0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%neg/wr", of_NEG_WR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%new/cobj",  of_NEW_COBJ,  1, {OA_VPI_PTR,OA_NONE,  OA_NONE} },
      { "%new/darray",of_NEW_DARRAY,2, {OA_BIT1,   OA_STRING,OA_NONE} },
      { "%noop",   of_NOOP,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%nor",    of_NOR,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%nor/r",  of_NORR,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%null",   of_NULL,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%or",     of_OR,     0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%or/r",   of_ORR,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%pad/s",  of_PAD_S,  1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%pad/u",  of_PAD_U,  1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%part/s", of_PART_S, 1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%part/u", of_PART_U, 1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%parti/s",of_PARTI_S,3,  {OA_NUMBER,   OA_BIT1,     OA_BIT2} },
      { "%parti/u",of_PARTI_U,3,  {OA_NUMBER,   OA_BIT1,     OA_BIT2} },
      { "%pop/obj", of_POP_OBJ, 2, {OA_BIT1,    OA_BIT2,     OA_NONE} },
      { "%pop/real",of_POP_REAL,1, {OA_NUMBER,  OA_NONE,     OA_NONE} },
      { "%pop/str", of_POP_STR, 1, {OA_NUMBER,  OA_NONE,     OA_NONE} },
      { "%pop/vec4",of_POP_VEC4,1, {OA_NUMBER,  OA_NONE,     OA_NONE} },
      { "%pow",     of_POW,     0,  {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%pow/s",   of_POW_S,   0,  {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%pow/wr",  of_POW_WR,  0,  {OA_NONE,   OA_NONE,     OA_NONE} },
      { "%prop/obj",of_PROP_OBJ,2,  {OA_NUMBER,   OA_BIT1,     OA_NONE} },
      { "%prop/queue/size", of_PROP_QUEUE_SIZE,  1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%prop/r",  of_PROP_R,  1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%prop/str",of_PROP_STR,1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%prop/v",  of_PROP_V,  1,  {OA_NUMBER,   OA_NONE,     OA_NONE} },
      { "%push/ix/vec4", of_PUSH_IX_VEC4, 3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%pushi/real",of_PUSHI_REAL,2,{OA_BIT1,   OA_BIT2,   OA_NONE} },
      { "%pushi/str", of_PUSHI_STR, 1,{OA_STRING, OA_NONE,   OA_NONE} },
      { "%pushi/vec4",of_PUSHI_VEC4,3,{OA_BIT1,   OA_BIT2,   OA_NUMBER} },
      { "%pushv/str", of_PUSHV_STR, 0,{OA_NONE,   OA_NONE,   OA_NONE} },
      { "%putc/str/vec4",of_PUTC_STR_VEC4,2,{OA_FUNC_PTR,OA_BIT1,OA_NONE} },
      { "%qinsert/obj", of_QINSERT_OBJ, 2,{OA_FUNC_PTR,OA_BIT1,OA_NONE} },
      { "%qinsert/prop/r",   of_QINSERT_PROP_R,   2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%qinsert/prop/str", of_QINSERT_PROP_STR, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%qinsert/prop/v",   of_QINSERT_PROP_V,   3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%qinsert/real",of_QINSERT_REAL,2,{OA_FUNC_PTR,OA_BIT1,OA_NONE} },
      { "%qinsert/str", of_QINSERT_STR, 2,{OA_FUNC_PTR,OA_BIT1,OA_NONE} },
      { "%qinsert/v",   of_QINSERT_V,   3,{OA_FUNC_PTR,OA_BIT1,OA_BIT2} },
      { "%qpop/b/obj", of_QPOP_B_OBJ, 1,{OA_FUNC_PTR,OA_NONE,OA_NONE} },
      { "%qpop/b/real",of_QPOP_B_REAL,1,{OA_FUNC_PTR,OA_NONE,OA_NONE} },
      { "%qpop/b/str", of_QPOP_B_STR, 1,{OA_FUNC_PTR,OA_NONE,OA_NONE} },
      { "%qpop/b/v",   of_QPOP_B_V,   2,{OA_FUNC_PTR,OA_BIT1,OA_NONE} },
      { "%qpop/f/obj", of_QPOP_F_OBJ, 1,{OA_FUNC_PTR,OA_NONE,OA_NONE} },
      { "%qpop/f/real",of_QPOP_F_REAL,1,{OA_FUNC_PTR,OA_NONE,OA_NONE} },
      { "%qpop/f/str", of_QPOP_F_STR, 1,{OA_FUNC_PTR,OA_NONE,OA_NONE} },
      { "%qpop/f/v",   of_QPOP_F_V,   2,{OA_FUNC_PTR,OA_BIT1,OA_NONE} },
      { "%qpop/prop/b/r",   of_QPOP_PROP_B_REAL, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%qpop/prop/b/str", of_QPOP_PROP_B_STR, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%qpop/prop/b/v",   of_QPOP_PROP_B_V,    2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%qpop/prop/f/r",   of_QPOP_PROP_F_REAL, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%qpop/prop/f/str", of_QPOP_PROP_F_STR, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%qpop/prop/f/v",   of_QPOP_PROP_F_V,    2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%qslice", of_QSLICE, 0, {OA_NONE, OA_NONE, OA_NONE} },
      { "%queue/append_obj", of_QUEUE_APPEND_OBJ, 0, {OA_NONE, OA_NONE, OA_NONE} },
      { "%queue/append_word", of_QUEUE_APPEND_WORD, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/copy", of_QUEUE_COPY, 3, {OA_BIT1, OA_BIT2, OA_STRING} },
      { "%queue/find/index/prop/v", of_QUEUE_FIND_INDEX_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/find/index/v", of_QUEUE_FIND_INDEX_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/find/prop/v", of_QUEUE_FIND_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/find/v", of_QUEUE_FIND_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/find_first/index/prop/v", of_QUEUE_FIND_FIRST_INDEX_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/find_first/index/v", of_QUEUE_FIND_FIRST_INDEX_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/find_first/prop/v", of_QUEUE_FIND_FIRST_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/find_first/v", of_QUEUE_FIND_FIRST_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/find_last/index/prop/v", of_QUEUE_FIND_LAST_INDEX_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/find_last/index/v", of_QUEUE_FIND_LAST_INDEX_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/find_last/prop/v", of_QUEUE_FIND_LAST_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/find_last/v", of_QUEUE_FIND_LAST_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/max/obj/r", of_QUEUE_MAX_OBJ_R, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/max/obj/s", of_QUEUE_MAX_OBJ_S, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/max/obj/v", of_QUEUE_MAX_OBJ_V, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/max/obj/v/s", of_QUEUE_MAX_OBJ_V_S, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/max/prop/v", of_QUEUE_MAX_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/max/prop/v/s", of_QUEUE_MAX_PROP_V_S, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/max/v", of_QUEUE_MAX_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/max/v/s", of_QUEUE_MAX_V_S, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/min/obj/r", of_QUEUE_MIN_OBJ_R, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/min/obj/s", of_QUEUE_MIN_OBJ_S, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/min/obj/v", of_QUEUE_MIN_OBJ_V, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/min/obj/v/s", of_QUEUE_MIN_OBJ_V_S, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/min/prop/v", of_QUEUE_MIN_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/min/prop/v/s", of_QUEUE_MIN_PROP_V_S, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/min/v", of_QUEUE_MIN_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/min/v/s", of_QUEUE_MIN_V_S, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/new_empty", of_QUEUE_NEW_EMPTY, 2, {OA_BIT1, OA_STRING, OA_NONE} },
      { "%queue/size", of_QUEUE_SIZE, 1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%queue/unique/index/obj/r", of_QUEUE_UNIQUE_INDEX_OBJ_R, 0, {OA_NONE, OA_NONE, OA_NONE} },
      { "%queue/unique/index/obj/s", of_QUEUE_UNIQUE_INDEX_OBJ_S, 0, {OA_NONE, OA_NONE, OA_NONE} },
      { "%queue/unique/index/obj/v", of_QUEUE_UNIQUE_INDEX_OBJ_V, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/unique/index/prop/v", of_QUEUE_UNIQUE_INDEX_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/unique/index/v", of_QUEUE_UNIQUE_INDEX_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/unique/obj/r", of_QUEUE_UNIQUE_OBJ_R, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/unique/obj/s", of_QUEUE_UNIQUE_OBJ_S, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/unique/obj/v", of_QUEUE_UNIQUE_OBJ_V, 1, {OA_BIT1, OA_NONE, OA_NONE} },
      { "%queue/unique/prop/v", of_QUEUE_UNIQUE_PROP_V, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%queue/unique/v", of_QUEUE_UNIQUE_V, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%queue/unique/with/prop/v", of_QUEUE_UNIQUE_WITH_PROP_V, 3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%queue/unique/with/v", of_QUEUE_UNIQUE_WITH_V, 3, {OA_FUNC_PTR, OA_BIT1, OA_BIT2} },
      { "%queue/word", of_QUEUE_WORD, 3, {OA_FUNC_PTR, OA_BIT1, OA_BIT2} },
      { "%queue/word/prop", of_QUEUE_WORD_PROP, 3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%ref/bind", of_REF_BIND, 1,{OA_FUNC_PTR,OA_NONE,   OA_NONE} },
      { "%ref/get",  of_REF_GET,  1,{OA_FUNC_PTR,OA_NONE,   OA_NONE} },
      { "%ref/net",  of_REF_NET,  1,{OA_FUNC_PTR,OA_NONE,   OA_NONE} },
      { "%ref/prop", of_REF_PROP, 1,{OA_NUMBER,  OA_NONE,   OA_NONE} },
      { "%release/net",of_RELEASE_NET,3,{OA_FUNC_PTR,OA_BIT1,OA_BIT2} },
      { "%release/reg",of_RELEASE_REG,3,{OA_FUNC_PTR,OA_BIT1,OA_BIT2} },
      { "%release/wr", of_RELEASE_WR, 2,{OA_FUNC_PTR,OA_BIT1,OA_NONE} },
      { "%replicate", of_REPLICATE,   1,{OA_NUMBER,  OA_NONE,OA_NONE} },
      { "%ret/putc/vec4",of_RET_PUTC_VEC4,2,{OA_NUMBER,OA_BIT1,OA_NONE} },
      { "%ret/real",  of_RET_REAL,    1,{OA_NUMBER,  OA_NONE,OA_NONE} },
      { "%ret/str",   of_RET_STR,     1,{OA_NUMBER,  OA_NONE,OA_NONE} },
      { "%ret/vec4",  of_RET_VEC4,    3,{OA_NUMBER,  OA_BIT1,OA_BIT2} },
      { "%retload/real",of_RETLOAD_REAL,1,{OA_NUMBER,  OA_NONE,OA_NONE} },
      { "%retload/str", of_RETLOAD_STR, 1,{OA_NUMBER,  OA_NONE,OA_NONE} },
      { "%retload/vec4",of_RETLOAD_VEC4,1,{OA_NUMBER,  OA_NONE,OA_NONE} },
      { "%reverse/obj", of_REVERSE_OBJ, 1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%reverse/prop/obj", of_REVERSE_PROP_OBJ, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%rsort/obj", of_RSORT_OBJ, 1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%rsort/obj/s", of_RSORT_OBJ_S, 1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%rsort/prop/obj", of_RSORT_PROP_OBJ, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%rsort/prop/obj/s", of_RSORT_PROP_OBJ_S, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%scope/vif", of_SCOPE_VIF, 1, {OA_VPI_PTR, OA_NONE, OA_NONE} },
      { "%scopy",  of_SCOPY,  0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%set/dar/obj/real",of_SET_DAR_OBJ_REAL,1,{OA_NUMBER,OA_NONE,OA_NONE} },
      { "%set/dar/obj/str", of_SET_DAR_OBJ_STR, 1,{OA_NUMBER,OA_NONE,OA_NONE} },
      { "%set/dar/obj/vec4",of_SET_DAR_OBJ_VEC4,1,{OA_NUMBER,OA_NONE,OA_NONE} },
      { "%shiftl",   of_SHIFTL,   1, {OA_NUMBER, OA_NONE,   OA_NONE} },
      { "%shiftr",   of_SHIFTR,   1, {OA_NUMBER, OA_NONE,   OA_NONE} },
      { "%shiftr/s", of_SHIFTR_S, 1, {OA_NUMBER, OA_NONE,   OA_NONE} },
      { "%shuffle/obj", of_SHUFFLE_OBJ, 1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%shuffle/prop/obj", of_SHUFFLE_PROP_OBJ, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%sort/key", of_SORT_KEY, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%sort/obj", of_SORT_OBJ, 1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%sort/obj/s", of_SORT_OBJ_S, 1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%sort/prop/obj", of_SORT_PROP_OBJ, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%sort/prop/obj/s", of_SORT_PROP_OBJ_S, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%split/vec4",    of_SPLIT_VEC4,    1,{OA_NUMBER,   OA_NONE, OA_NONE} },
      { "%store/dar/obj", of_STORE_DAR_OBJ, 1,{OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%store/dar/r",   of_STORE_DAR_R,   1,{OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%store/dar/str", of_STORE_DAR_STR, 1,{OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%store/dar/vec4",of_STORE_DAR_VEC4,1,{OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%store/obj",   of_STORE_OBJ,   1, {OA_FUNC_PTR,OA_NONE, OA_NONE} },
      { "%store/obja",  of_STORE_OBJA,  2, {OA_ARR_PTR, OA_BIT1, OA_NONE} },
      { "%store/prop/dar/r",   of_STORE_PROP_DAR_R,   1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%store/prop/dar/str", of_STORE_PROP_DAR_STR, 1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%store/prop/dar/vec4",of_STORE_PROP_DAR_VEC4,1, {OA_NUMBER, OA_NONE, OA_NONE} },
      { "%store/prop/obj",of_STORE_PROP_OBJ,2, {OA_NUMBER,  OA_BIT1, OA_NONE} },
      { "%store/prop/qb/r",   of_STORE_PROP_QB_R,   2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%store/prop/qb/str", of_STORE_PROP_QB_STR, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%store/prop/qb/v",   of_STORE_PROP_QB_V,   3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%store/prop/qdar/r",   of_STORE_PROP_QDAR_R,   2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%store/prop/qdar/str", of_STORE_PROP_QDAR_STR, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%store/prop/qdar/v",   of_STORE_PROP_QDAR_V,   3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%store/prop/qf/r",   of_STORE_PROP_QF_R,   2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%store/prop/qf/str", of_STORE_PROP_QF_STR, 2, {OA_NUMBER, OA_BIT1, OA_NONE} },
      { "%store/prop/qf/v",   of_STORE_PROP_QF_V,   3, {OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%store/prop/r",  of_STORE_PROP_R,  1, {OA_NUMBER,  OA_NONE, OA_NONE} },
      { "%store/prop/str",of_STORE_PROP_STR,1, {OA_NUMBER,  OA_NONE, OA_NONE} },
      { "%store/prop/v",  of_STORE_PROP_V,  2, {OA_NUMBER,  OA_BIT1, OA_NONE} },
      { "%store/prop/v/off",of_STORE_PROP_V_OFF,3,{OA_NUMBER, OA_BIT1, OA_BIT2} },
      { "%store/qb/obj", of_STORE_QB_OBJ,  2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qb/r",   of_STORE_QB_R,    2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qb/str", of_STORE_QB_STR,  2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qb/v",   of_STORE_QB_V,    3, {OA_FUNC_PTR, OA_BIT1, OA_BIT2} },
      { "%store/qdar/obj",of_STORE_QDAR_OBJ,2,{OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qdar/r",  of_STORE_QDAR_R,  2,{OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qdar/str",of_STORE_QDAR_STR,2,{OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qdar/v",  of_STORE_QDAR_V,  3,{OA_FUNC_PTR, OA_BIT1, OA_BIT2} },
      { "%store/qf/obj", of_STORE_QF_OBJ,  2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qf/r",   of_STORE_QF_R,    2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qf/str", of_STORE_QF_STR,  2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qf/v",   of_STORE_QF_V,    3, {OA_FUNC_PTR, OA_BIT1, OA_BIT2} },
      { "%store/qobj/obj", of_STORE_QOBJ_OBJ, 2, {OA_FUNC_PTR, OA_BIT1, OA_NONE} },
      { "%store/qobj/r",  of_STORE_QOBJ_R,  2, {OA_FUNC_PTR,OA_BIT1, OA_NONE} },
      { "%store/qobj/str",of_STORE_QOBJ_STR,2, {OA_FUNC_PTR,OA_BIT1, OA_NONE} },
      { "%store/qobj/v",  of_STORE_QOBJ_V,  3, {OA_FUNC_PTR,OA_BIT1, OA_BIT2} },
      { "%store/real",    of_STORE_REAL,    1, {OA_FUNC_PTR,OA_NONE, OA_NONE} },
      { "%store/reala",   of_STORE_REALA,   2, {OA_ARR_PTR, OA_BIT1, OA_NONE} },
      { "%store/str",     of_STORE_STR,     1, {OA_FUNC_PTR,OA_NONE, OA_NONE} },
      { "%store/stra",    of_STORE_STRA,    2, {OA_ARR_PTR, OA_BIT1, OA_NONE} },
      { "%store/vec4",    of_STORE_VEC4,    3, {OA_FUNC_PTR,OA_BIT1, OA_BIT2} },
      { "%store/vec4a",   of_STORE_VEC4A,   3, {OA_ARR_PTR, OA_BIT1, OA_BIT2} },
      { "%store/vif",     of_STORE_VIF,     3, {OA_STRING,  OA_BIT1, OA_BIT2} },
      { "%sub",    of_SUB,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%sub/wr", of_SUB_WR, 0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%subi",   of_SUBI,   3,  {OA_BIT1,     OA_BIT2,     OA_NUMBER} },
      { "%substr",     of_SUBSTR,     2,{OA_BIT1,    OA_BIT2, OA_NONE} },
      { "%substr/vec4",of_SUBSTR_VEC4,2,{OA_BIT1,    OA_BIT2, OA_NONE} },
      { "%swctx/rd",     of_SWCTX_RD,     0,{OA_NONE,    OA_NONE,    OA_NONE} },
      { "%test_nul",     of_TEST_NUL,     1,{OA_FUNC_PTR,OA_NONE,    OA_NONE} },
      { "%test_nul/a",   of_TEST_NUL_A,   2,{OA_ARR_PTR, OA_BIT1,    OA_NONE} },
      { "%test_nul/obj", of_TEST_NUL_OBJ, 0,{OA_NONE,    OA_NONE,    OA_NONE} },
      { "%test_nul/prop",of_TEST_NUL_PROP,2,{OA_NUMBER,  OA_BIT1,    OA_NONE} },
      { "%uparr/and/obj/v",      of_UPARR_AND_OBJ_V,      1, {OA_BIT1,     OA_NONE, OA_NONE} },
      { "%uparr/load/net",       of_UPARR_LOAD_NET,       1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%uparr/or/obj/v",       of_UPARR_OR_OBJ_V,       1, {OA_BIT1,     OA_NONE, OA_NONE} },
      { "%uparr/product/obj/r",  of_UPARR_PRODUCT_OBJ_REAL, 0, {OA_NONE,   OA_NONE, OA_NONE} },
      { "%uparr/product/obj/v",  of_UPARR_PRODUCT_OBJ_V,  1, {OA_BIT1,     OA_NONE, OA_NONE} },
      { "%uparr/product/r",      of_UPARR_PRODUCT_REAL,   1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%uparr/sum/obj/r",      of_UPARR_SUM_OBJ_REAL,    0, {OA_NONE,    OA_NONE, OA_NONE} },
      { "%uparr/sum/obj/v",      of_UPARR_SUM_OBJ_V,      1, {OA_BIT1,     OA_NONE, OA_NONE} },
      { "%uparr/sum/r",          of_UPARR_SUM_REAL,       1, {OA_FUNC_PTR, OA_NONE, OA_NONE} },
      { "%uparr/xor/obj/v",      of_UPARR_XOR_OBJ_V,      1, {OA_BIT1,     OA_NONE, OA_NONE} },
      { "%wait",   of_WAIT,   1,  {OA_WAIT_PTR, OA_NONE,     OA_NONE} },
      { "%wait/fork",of_WAIT_FORK,0,{OA_NONE,   OA_NONE,     OA_NONE} },
      { "%wait/obj", of_WAIT_OBJ, 1,{OA_NUMBER, OA_NONE,     OA_NONE} },
      { "%wait/vif",of_WAIT_VIF,0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%xnor",   of_XNOR,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%xnor/r", of_XNORR,  0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%xor",    of_XOR,    0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { "%xor/r",  of_XORR,   0,  {OA_NONE,     OA_NONE,     OA_NONE} },
      { 0, of_NOOP, 0, {OA_NONE, OA_NONE, OA_NONE} }
};

static const unsigned opcode_count =
                    sizeof(opcode_table)/sizeof(*opcode_table) - 1;

static int opcode_compare(const void*k, const void*r)
{
      const char*kp = static_cast<const char*>(k);
      const struct opcode_table_s*rp = static_cast<const struct opcode_table_s*>(r);
      return strcmp(kp, rp->mnemonic);
}

/*
 * Keep a symbol table of addresses within code space. Labels on
 * executable opcodes are mapped to their address here.
 */
static symbol_table_t sym_codespace = 0;

/*
 * Keep a symbol table of functors mentioned in the source. This table
 * is used to resolve references as they come.
 */
static symbol_table_t sym_functors = 0;

/*
 * VPI objects are indexed during compile time so that they can be
 * linked together as they are created. This symbol table matches
 * labels to vpiHandles.
 */
static symbol_table_t sym_vpi = 0;


/*
 * If a functor parameter makes a forward reference to a functor, then
 * I need to save that reference and resolve it after the functors are
 * created. Use this structure to keep the unresolved references in an
 * unsorted singly linked list.
 *
 * The postpone_functor_input arranges for a functor input to be
 * resolved and connected at cleanup. This is used if the symbol is
 * defined after its use in a functor. The ptr parameter is the
 * complete vvp_input_t for the input port.
 */


/*
 *  Add a functor to the symbol table
 */

void define_functor_symbol(const char*label, vvp_net_t*net)
{
      symbol_value_t val;
      val.net = net;
      sym_set_value(sym_functors, label, val);
}

static vvp_net_t*lookup_functor_symbol(const char*label)
{
      assert(sym_functors);
      symbol_value_t val = sym_get_value(sym_functors, label);
      return val.net;
}

vpiHandle vvp_lookup_handle(const char*label)
{
      symbol_value_t val = sym_get_value(sym_vpi, label);
      if (val.ptr) return (vpiHandle) val.ptr;
      return 0;
}

vvp_net_t* vvp_net_lookup(const char*label)
{
      static bool t0_trigger_generated = false;

        /* First, look to see if the symbol is a vpi object of some
	   sort. If it is, then get the vvp_ipoint_t pointer out of
	   the vpiHandle. */
      symbol_value_t val = sym_get_value(sym_vpi, label);
      if (val.ptr) {
	    vpiHandle vpi = static_cast<vpiHandle>(val.ptr);
	    switch (vpi->get_type_code()) {
		case vpiNet:
		case vpiReg:
		case vpiBitVar:
		case vpiByteVar:
		case vpiShortIntVar:
		case vpiIntVar:
		case vpiLongIntVar:
		case vpiIntegerVar: {
		      const __vpiSignal*sig = dynamic_cast<__vpiSignal*>(vpi);
		      return sig->node;
		}

		case vpiRealVar: {
		      const __vpiRealVar*sig = dynamic_cast<__vpiRealVar*>(vpi);
		      return sig->net;
		}

		case vpiStringVar:
		case vpiArrayVar:
		case vpiClassVar: {
		      const __vpiBaseVar*sig = dynamic_cast<__vpiBaseVar*>(vpi);
		      return sig->get_net();
		}

		case vpiNamedEvent: {
		      const __vpiNamedEvent*tmp = dynamic_cast<__vpiNamedEvent*>(vpi);
		      return tmp->funct;
		}

		default:
		  fprintf(stderr, "Unsupported type %d.\n",
		          vpi->get_type_code());
		  assert(0);
	    }
      }


	/* Failing that, look for a general functor. */
      vvp_net_t*tmp = lookup_functor_symbol(label);

	// This is a special label used to create a T0 trigger for the
	// always_comb/latch processes.
     if (! t0_trigger_generated && (strcmp(label, "E_0x0") == 0)) {
	      // This should never happen, but if it does then the E_0x0
	      // event generation may need to be explicitly generated in
	      // the compiler output instead of implicitly in this code.
	    assert(! vpip_peek_current_scope()->is_automatic());
	    t0_trigger_generated = true;
	      // Create a local event with no name for the T0 trigger
	    compile_named_event(strdup(label), strcpy(new char [1],""), true);
	    tmp = vvp_net_lookup(label);
	    assert(tmp);
	      // Create a trigger for the T0 event.
	    vvp_net_ptr_t ptr (tmp, 0);
	    schedule_t0_trigger(ptr);
     }

      return tmp;
}

/*
 * The resolv_list_s is the base class for a symbol resolve action, and
 * the resolv_list is an unordered list of these resolve actions. Some
 * function creates an instance of a resolv_list_s object that
 * contains the data pertinent to that resolution request, and
 * executes it with the resolv_submit function. If the operation can
 * complete, then the resolv_submit deletes the object. Otherwise, it
 * pushes it onto the resolv_list for later processing.
 *
 * Derived classes implement the resolve function to perform the
 * actual binding or resolution that the instance requires. If the
 * function succeeds, the resolve method returns true and the object
 * can be deleted any time.
 *
 * The mes parameter of the resolve method tells the resolver that
 * this call is its last chance. If it cannot complete the operation,
 * it must print an error message and return false.
 */
static resolv_list_s*resolv_list = 0;

resolv_list_s::~resolv_list_s()
{
      free(label_);
}

void resolv_submit(resolv_list_s*cur)
{
      if (cur->resolve()) {
	    delete cur;
	    return;
      }

      cur->next = resolv_list;
      resolv_list = cur;
}


/*
 * Look up vvp_nets in the symbol table. The "source" is the label for
 * the net that I want to feed, and net->port[port] is the vvp_net
 * input that I want that node to feed into. When the name is found,
 * put net->port[port] into the fan-out list for that node.
 */
struct vvp_net_resolv_list_s: public resolv_list_s {

      explicit vvp_net_resolv_list_s(char*l) : resolv_list_s(l) { }
	// port to be driven by the located node.
      vvp_net_ptr_t port;
      virtual bool resolve(bool mes) override;
};

bool vvp_net_resolv_list_s::resolve(bool mes)
{
      vvp_net_t*tmp = vvp_net_lookup(label());

      if (tmp) {
	      // Link the input port to the located output.
	    tmp->link(port);
	    return true;
      }

      if (mes)
	    fprintf(stderr, "unresolved vvp_net reference: %s\n", label());

      return false;
}

inline static
void postpone_functor_input(vvp_net_ptr_t port, char*lab)
{
      struct vvp_net_resolv_list_s*res = new struct vvp_net_resolv_list_s(lab);
      res->port   = port;

      resolv_submit(res);
}


/*
 *  Generic functor reference lookup.
 */

struct functor_gen_resolv_list_s: public resolv_list_s {
      explicit functor_gen_resolv_list_s(char*txt) : resolv_list_s(txt) {
	    ref = 0;
      }
      vvp_net_t**ref;
      virtual bool resolve(bool mes) override;
};

bool functor_gen_resolv_list_s::resolve(bool mes)
{
      vvp_net_t*tmp = vvp_net_lookup(label());

      if (tmp) {
	    *ref = tmp;
	    return true;
      }

      if (mes)
	    fprintf(stderr, "unresolved functor reference: %s\n", label());

      return false;
}

void functor_ref_lookup(vvp_net_t**ref, char*lab)
{
      struct functor_gen_resolv_list_s*res =
	    new struct functor_gen_resolv_list_s(lab);

      res->ref    = ref;

      resolv_submit(res);
}

/*
 *  Vector signal reference lookup.
 */

struct vec_sig_resolv_list_s: public resolv_list_s {
      explicit vec_sig_resolv_list_s(char*txt) : resolv_list_s(txt) {
	    sig = 0;
      }
      vvp_signal_value**sig;
      bool resolve(bool mes) override;
};

bool vec_sig_resolv_list_s::resolve(bool mes)
{
      vvp_net_t*tmp1 = vvp_net_lookup(label());

      if (tmp1) {
	    vvp_signal_value*tmp2 = dynamic_cast<vvp_signal_value*>(tmp1->fil);
	    if (tmp2) {
		  *sig = tmp2;
		  return true;
	    }
	    if (mes)
		  fprintf(stderr, "%s is not a vector signal\n", label());
	    return false;
      }

      if (mes)
	    fprintf(stderr, "unresolved functor reference: %s\n", label());

      return false;
}

void vec_sig_ref_lookup(vvp_signal_value**sig, char*lab)
{
      struct vec_sig_resolv_list_s*res =
	    new struct vec_sig_resolv_list_s(lab);

      res->sig = sig;

      resolv_submit(res);
}

struct wait_gen_resolv_list_s: public resolv_list_s {
      wait_gen_resolv_list_s(waitable_hooks_s**ref, char*txt)
      : resolv_list_s(txt), ref_(ref)
      {
      }

      bool resolve(bool mes) override;

    private:
      waitable_hooks_s**ref_;
};

bool wait_gen_resolv_list_s::resolve(bool mes)
{
      vvp_net_t*net = vvp_net_lookup(label());
      if (net) {
	    *ref_ = dynamic_cast<waitable_hooks_s*>(net->fun);
	    if (*ref_) return true;
      }

      if (mes) {
	    fprintf(stderr, "unresolved wait reference: %s\n", label());
      }
      return false;
}

static void wait_ref_lookup(waitable_hooks_s**ref, char*lab)
{
      resolv_submit(new wait_gen_resolv_list_s(ref, lab));
}

/*
 *  vpiHandle lookup
 */

struct vpi_handle_resolv_list_s: public resolv_list_s {
      explicit vpi_handle_resolv_list_s(char*lab) : resolv_list_s(lab) {
	    handle = NULL;
      }
      virtual bool resolve(bool mes) override;
      vpiHandle *handle;
      unsigned bit_plus_one = 0;
};

bool vpi_handle_resolv_list_s::resolve(bool mes)
{
      symbol_value_t val = sym_get_value(sym_vpi, label());
      if (!val.ptr) {
	    // check for thread access symbols
	    unsigned base, wid;
	    size_t n = 0;
	    char ss[32];
	    if (2 == sscanf(label(), "W<%u,%31[r]>%zn", &base, ss, &n)
		       && n == strlen(label())) {

		  val.ptr = vpip_make_vthr_word(base, ss);
		  sym_set_value(sym_vpi, label(), val);

	    } else if (1 == sscanf(label(), "S<%u,str>%zn", &base, &n)
		       && n == strlen(label())) {

		  val.ptr = vpip_make_vthr_str_stack(base);
		  sym_set_value(sym_vpi, label(), val);

	    } else if (3 == sscanf(label(), "S<%u,vec4,%31[su]%u>%zn", &base, ss, &wid, &n)
		       && n == strlen(label())) {

		  bool signed_flag = false;
		  for (char*fp = ss ;  *fp ;  fp += 1) switch (*fp) {
		      case 's':
			signed_flag = true;
			break;
		      case 'u':
			signed_flag = false;
			break;
		      default:
			break;
		  }
		  val.ptr = vpip_make_vthr_vec4_stack(base, signed_flag, wid);
		  sym_set_value(sym_vpi, label(), val);
	    }

      }

      if (!val.ptr) {
	    // check for memory word  M<mem,base,wid>
      }

      if (strcmp(label(), "null") == 0) {
	    val.ptr = vpip_make_null_const();
	    sym_set_value(sym_vpi, label(), val);
      }

      if (val.ptr) {
	    *handle = static_cast<vpiHandle>(val.ptr);
            if (bit_plus_one) {
                  auto*sig = dynamic_cast<__vpiSignal*>(*handle);
                  if (!sig || bit_plus_one > sig->width()) return false;
                  int step = sig->msb.get_value() >= sig->lsb.get_value() ? 1 : -1;
                  *handle = sig->get_index(sig->lsb.get_value() + step*(int)(bit_plus_one-1));
            }
	    return true;
      }

      if (mes)
	    fprintf(stderr, "unresolved vpi name lookup: %s\n", label());

      return false;
}

static void resolve_path_terminal(vpiHandle*handle, struct symb_s terminal)
{
      auto*res = new vpi_handle_resolv_list_s(terminal.text);
      res->handle = handle;
      res->bit_plus_one = terminal.idx;
      resolv_submit(res);
}

void compile_vpi_lookup(vpiHandle *handle, char*label)
{
      if (strcmp(label, "$time") == 0) {
	    *handle = vpip_sim_time(vpip_peek_current_scope(), false);
	    free(label);
	    return;
      }

      if (strcmp(label, "$stime") == 0) {
	    *handle = vpip_sim_time(vpip_peek_current_scope(), true);
	    free(label);
	    return;
      }

      if (strcmp(label, "$realtime") == 0) {
	    *handle = vpip_sim_realtime(vpip_peek_current_scope());
	    free(label);
	    return;
      }

      if (strcmp(label, "$simtime") == 0) {
	    *handle = vpip_sim_time(0, false);
	    free(label);
	    return;
      }

      struct vpi_handle_resolv_list_s*res
	    = new struct vpi_handle_resolv_list_s(label);

      res->handle = handle;
      resolv_submit(res);
}

/*
 * Code Label lookup
 */

struct code_label_resolv_list_s: public resolv_list_s {
      explicit code_label_resolv_list_s(char*lab, bool cptr2) : resolv_list_s(lab) {
	    code = NULL;
	    cptr2_flag = cptr2;
      }
      struct vvp_code_s *code;
      bool cptr2_flag;
      virtual bool resolve(bool mes) override;
};

bool code_label_resolv_list_s::resolve(bool mes)
{
      symbol_value_t val = sym_get_value(sym_codespace, label());
      if (val.ptr) {
	    if (cptr2_flag)
		  code->cptr2 = reinterpret_cast<vvp_code_t>(val.ptr);
	    else
		  code->cptr = reinterpret_cast<vvp_code_t>(val.ptr);
	    return true;
      }

      if (mes)
	    fprintf(stderr, "unresolved code label: %s\n", label());

      return false;
}

void code_label_lookup(struct vvp_code_s *code, char *label, bool cptr2)
{
      struct code_label_resolv_list_s *res
	    = new struct code_label_resolv_list_s(label, cptr2);

      res->code  = code;

      resolv_submit(res);
}

struct code_array_resolv_list_s: public resolv_list_s {
      explicit code_array_resolv_list_s(char*lab) : resolv_list_s(lab) {
	    code = NULL;
      }
      struct vvp_code_s *code;
      virtual bool resolve(bool mes) override;
};

bool code_array_resolv_list_s::resolve(bool mes)
{
      code->array = array_find(label());
      if (code->array != 0) {
	    return true;
      }

      if (mes)
	    fprintf(stderr, "Array unresolved: %s\n", label());

      return false;
}

static void compile_array_lookup(struct vvp_code_s*code, char*label)
{
      struct code_array_resolv_list_s *res
	    = new struct code_array_resolv_list_s(label);

      res->code  = code;

      resolv_submit(res);
}

/*
 * Add an entry to the virtual function table of a class. The labels
 * may all be defined later in the source file.
 */
struct virt_resolv_list_s: public resolv_list_s {
      virt_resolv_list_s(char*cls, char*scope, char*code)
      : resolv_list_s(cls), scope_(scope), code_(code) { }
      ~virt_resolv_list_s() override { free(scope_); free(code_); }
      virtual bool resolve(bool mes) override;
      char*scope_;
      char*code_;
};

bool virt_resolv_list_s::resolve(bool mes)
{
      symbol_value_t cls = sym_get_value(sym_vpi, label());
      symbol_value_t scope = sym_get_value(sym_vpi, scope_);
      symbol_value_t code = sym_get_value(sym_codespace, code_);
      if (cls.ptr && scope.ptr && code.ptr) {
	    class_type*defn = dynamic_cast<class_type*>(static_cast<vpiHandle>(cls.ptr));
	    assert(defn);
	    defn->set_virtual(static_cast<vpiHandle>(scope.ptr),
			      reinterpret_cast<vvp_code_t>(code.ptr));
	    return true;
      }

      if (mes)
	    fprintf(stderr, "unresolved virtual function table entry: %s\n", label());

      return false;
}

void compile_virt(char*cls, char*scope, char*code)
{
      resolv_submit(new virt_resolv_list_s(cls, scope, code));
}

/*
 * Set the base class of a class. The labels may both be defined later
 * in the source file.
 */
struct super_resolv_list_s: public resolv_list_s {
      super_resolv_list_s(char*cls, char*super)
      : resolv_list_s(cls), super_(super) { }
      ~super_resolv_list_s() override { free(super_); }
      virtual bool resolve(bool mes) override;
      char*super_;
};

bool super_resolv_list_s::resolve(bool mes)
{
      symbol_value_t cls = sym_get_value(sym_vpi, label());
      symbol_value_t super = sym_get_value(sym_vpi, super_);
      if (cls.ptr && super.ptr) {
	    class_type*defn = dynamic_cast<class_type*>(static_cast<vpiHandle>(cls.ptr));
	    class_type*base = dynamic_cast<class_type*>(static_cast<vpiHandle>(super.ptr));
	    assert(defn && base);
	    defn->set_super(base);
	    return true;
      }

      if (mes)
	    fprintf(stderr, "unresolved base class of class: %s\n", label());

      return false;
}

void compile_super(char*cls, char*super)
{
      resolv_submit(new super_resolv_list_s(cls, super));
}

static std::list<struct __vpiSysTaskCall*> scheduled_compiletf;

void compile_compiletf(struct __vpiSysTaskCall*obj)
{
      if (obj->defn->info.compiletf == 0)
	    return;

      scheduled_compiletf.push_back(obj);
}

/*
 * When parsing is otherwise complete, this function is called to do
 * the final stuff. Clean up deferred linking here.
 */

// Keep one transport per raw source while linking the timing declarations
// and their separately named delayed terminals.
static std::map<std::string,vvp_net_t*> timing_delays;
// Count timing roles so a signed RECREM can distinguish its own connection
// from another check observing the same clock or asynchronous input.
struct timing_source_roles {
      unsigned total = 0;
      unsigned standalone_rr_clocks = 0;
};
static std::map<std::string, timing_source_roles> restricted_timing_sources;
// A standalone data event reads its vector directly. A combined event on
// the same bit uses a scalar transport. Link their roles by declared bit
// before deciding whether that transport can shift.
struct indexed_timing_use {
      vvp_fun_tchk_delay* stream = nullptr;
      bool standalone = false;
};
static std::map<std::pair<std::string, unsigned>, indexed_timing_use> indexed_timing_uses;
static std::map<std::string, std::vector<vvp_net_t*> > width_sources;
static std::map<std::string, std::vector<vvp_net_t*> > period_sources;
static std::map<std::string,std::vector<vvp_net_t*> > setuphold_references;

struct signed_recrem_link {
      vvp_net_t*net;
      std::string control, clock;
      bool eligible, falling_clock;
};
static std::vector<signed_recrem_link> signed_recrem_links;

static vvp_net_t* timing_delay(const char*source)
{
      auto&stream = timing_delays[source];
      if (!stream) {
            stream = new vvp_net_t;
            stream->fun = new vvp_fun_tchk_delay(stream);
            input_connect(stream, 0, strdup(source));
      }
      return stream;
}

void compile_tchk_delay(char*label, struct symb_s source)
{
      // A force on one named delayed terminal must not override the shared
      // transport, another terminal, or a check's internal delivery.
      vvp_net_t*terminal = new vvp_net_t;
      terminal->fun = new vvp_fun_bufz;
      auto*stream = timing_delay(source.text);
      static_cast<vvp_fun_tchk_delay*>(stream->fun)->has_named_terminal = true;
      stream->link(vvp_net_ptr_t(terminal, 0));
      define_functor_symbol(label, terminal);
      free(label);
      free(source.text);
}

// Only HDL groups that actually request a delayed reference need a clock
// transport. Link before resolving forward references to raw input signals.
static void link_setuphold_references()
{
      for (const auto& group : setuphold_references) {
            vvp_time64_t magnitude = 0;
            for (auto*net : group.second) {
                  const auto*check = static_cast<vvp_fun_tchk_setuphold*>(net->fun);
                  magnitude = std::max(magnitude, check->negative_setup_magnitude());
            }
            if (!magnitude) continue;

            auto*stream_net = timing_delay(group.first.c_str());
            auto*stream = static_cast<vvp_fun_tchk_delay*>(stream_net->fun);
            const auto shift = magnitude + 1;
            bool valid = stream->checks.empty()
                      && !restricted_timing_sources.count(group.first);
            for (auto*net : group.second) {
                  const auto*check = static_cast<vvp_fun_tchk_setuphold*>(net->fun);
                  if (!check->accepts_reference_shift(shift)) {
                        valid = false;
                        break;
                  }
            }
            if (!valid) {
                  // Preserve the former zero approximation without changing
                  // the clock or the other checks sharing its source.
                  for (auto*net : group.second)
                        static_cast<vvp_fun_tchk_setuphold*>(net->fun)->approximate_negative_setup();
                  continue;
            }

            stream->shift = shift;
            for (auto*net : group.second) {
                  auto*check = static_cast<vvp_fun_tchk_setuphold*>(net->fun);
                  check->reference_shift = shift;
                  stream_net->link(vvp_net_ptr_t(net, 3));
            }
      }
}

// Two formal pins in a cell can resolve to one physical node. A second
// cell connected to the same board signals still owns its own checks.
static std::set<vpiHandle> aliased_timing_sources()
{
      std::set<vpiHandle> aliases;
      std::map<vpiHandle, std::map<vvp_net_t*, vpiHandle>> seen;
      auto record = [&](const std::string& label) {
            auto*signal = dynamic_cast<__vpiSignal*>(vvp_lookup_handle(label.c_str()));
            if (!signal) return;
            auto&first = seen[signal->vpi_handle(vpiScope)][signal->node];
            if (!first) first = signal;
            else if (first != signal) {
                  aliases.insert(first);
                  aliases.insert(signal);
            }
      };
      for (const auto& entry : restricted_timing_sources) record(entry.first);
      for (const auto& entry : setuphold_references) record(entry.first);
      for (const auto& entry : timing_delays) record(entry.first);
      return aliases;
}

// A pulse check has one input for both measurement edges.
static std::vector<vvp_net_t*> startup_pulse_checks(const std::string& signal)
{
      auto checks = width_sources[signal];
      const auto& periods = period_sources[signal];
      checks.insert(checks.end(), periods.begin(), periods.end());
      return checks;
}

// A falling-clock group can delay the release independently. For a rising
// clock, shift the paired data and clock together to preserve both
// SETUPHOLD windows and supply the same clock to the RECREM check.
static bool link_signed_recrem(const signed_recrem_link& link, const std::set<vpiHandle>& aliases)
{
      auto*rr = static_cast<vvp_fun_tchk_recrem*>(link.net->fun);
      vvp_time64_t clock = 0, control = 0;
      const bool startup = !rr->negative_recovery && !rr->negative_removal;
      if (!startup && !rr->joint_shifts(clock, control)) return false;
      if (setuphold_references.count(link.control)) return false;
      auto group = setuphold_references.find(link.clock);
      if (group == setuphold_references.end() || group->second.size() != 2) return false;
      auto*first = static_cast<vvp_fun_tchk_setuphold*>(group->second[0]->fun);
      const auto*other = static_cast<vvp_fun_tchk_setuphold*>(group->second[1]->fun);
      if (aliases.count(rr->vpi_tchk->reference_) || aliases.count(rr->vpi_tchk->data_) ||
          aliases.count(first->vpi_tchk->data_)) return false;
      auto*data = first->data_transport;
      const auto clock_it = timing_delays.find(link.clock);
      const auto control_it = timing_delays.find(link.control);
      if (clock_it == timing_delays.end() || control_it == timing_delays.end()) return false;
      auto*clock_stream = clock_it->second;
      auto*control_stream = control_it->second;
      auto*clk = static_cast<vvp_fun_tchk_delay*>(clock_stream->fun);
      auto*async = static_cast<vvp_fun_tchk_delay*>(control_stream->fun);
      if (!clk->checks.empty() || !async->checks.empty() || data->checks.size() != 2 ||
          !first->joint_data_pair(*other, link.falling_clock, startup)) return false;

      unsigned clock_roles = 1; // The RECREM clock.
      if (startup || link.falling_clock) {
            // compile_tchk_setuphold counts a qualified check once, even
            // when both events use &&&. Both checks belong to this group.
            for (auto*net : group->second) {
                  const auto*obj = static_cast<vvp_fun_tchk_setuphold*>(net->fun)->vpi_tchk;
                  if (obj->reference_condition_ || obj->data_condition_) ++clock_roles;
            }
      }

      if (link.falling_clock) {
            // Only the asynchronous input moves. Leave both SH event roles and
            // the clock WIDTH on their original paths. A control WIDTH measures
            // the pulse seen at the delayed terminal and retains its condition.
            if (clock || (!startup && !control) || clk->shift || async->shift ||
                !clk->has_named_terminal || !async->has_named_terminal) return false;
            const auto& control_widths = width_sources[link.control];
            clock_roles += width_sources[link.clock].size();
            // Standalone RECOVERY and REMOVAL use the unshifted clock.
            // Their reference inputs still count against the release.
            const auto&roles = restricted_timing_sources.at(link.clock);
            if (roles.total != clock_roles + roles.standalone_rr_clocks ||
                restricted_timing_sources.at(link.control).total != 1 + control_widths.size())
                  return false;
            auto*raw = vvp_net_lookup(link.control.c_str());
            if (!raw) return false;
            if (startup) {
                  rr->bind_startup_group({link.net, clock_stream, control_stream,
                                          {group->second[0], group->second[1]}, 0,
                                          {}, control_widths, raw});
                  return true;
            }
            for (auto*net : control_widths) {
                  const vvp_net_ptr_t terminal(net, 0);
                  raw->unlink(terminal);
                  control_stream->link(terminal);
            }
            async->shift = control;
            rr->bind_joint(0, control);
            control_stream->link(vvp_net_ptr_t(link.net, 2));
            return true;
      }

      std::vector<vvp_net_t*> clock_pulses, control_pulses;
      if (startup) {
            clock_pulses = startup_pulse_checks(link.clock);
            control_pulses = startup_pulse_checks(link.control);
      }
      if (restricted_timing_sources.at(link.clock).total != clock_roles + clock_pulses.size() ||
          restricted_timing_sources.at(link.control).total != 1 + control_pulses.size() ||
          data->unsupported_consumer ||
          data->shift > UINT64_MAX - clock) return false;
      if (startup) {
            if (!clk->has_named_terminal || !async->has_named_terminal ||
                !data->has_named_terminal || clk->shift || async->shift) return false;
            rr->bind_startup_group({link.net, clock_stream, control_stream,
                                    {group->second[0], group->second[1]}, 0,
                                    std::move(clock_pulses), std::move(control_pulses), nullptr});
            return true;
      }
      clk->shift = clock;
      async->shift = control;
      data->shift += clock;
      data->joint_recrem = true;
      for (auto*net : group->second) {
            auto*check = static_cast<vvp_fun_tchk_setuphold*>(net->fun);
            check->reference_shift = clock;
            if (clock) clock_stream->link(vvp_net_ptr_t(net, 3));
      }
      rr->bind_joint(clock, control);
      if (control) control_stream->link(vvp_net_ptr_t(link.net, 2));
      if (clock) clock_stream->link(vvp_net_ptr_t(link.net, 3));
      return true;
}

// A startup annotation may move a named clock only when all of its local
// timing consumers are compatible. A static shift already owns its links.
static void prepare_annotatable_setuphold_references(const std::set<vpiHandle>& aliases)
{
      for (auto& group : setuphold_references) {
            auto pos = timing_delays.find(group.first);
            if (pos == timing_delays.end() || restricted_timing_sources.count(group.first)) continue;
            auto*stream = static_cast<vvp_fun_tchk_delay*>(pos->second->fun);
            if (!stream->has_named_terminal || stream->shift || !stream->checks.empty()) continue;
            auto*clock = dynamic_cast<__vpiSignal*>(vvp_lookup_handle(group.first.c_str()));
            if (!clock || !clock->node || aliases.count(clock)) continue;
            // An unqualified event observes transitions on both polarities.
            if (std::any_of(group.second.begin(), group.second.end(), [](vvp_net_t*net) {
                  auto*check = static_cast<vvp_fun_tchk_setuphold*>(net->fun);
                  return !check->has_edge_qualifiers();
            })) continue;
            stream->reference_checks.swap(group.second);
            for (auto*net : stream->reference_checks)
                  static_cast<vvp_fun_tchk_setuphold*>(net->fun)->annotatable_reference = stream;
      }
}

void compile_cleanup(void)
{
      int lnerrs = -1;
      int nerrs = 0;
      int last;

      if (verbose_flag) {
	    fprintf(stderr, " ... Linking\n");
	    fflush(stderr);
      }

      link_setuphold_references();
      do {
	    resolv_list_s *res = resolv_list;
	    resolv_list = 0x0;
	    last = nerrs == lnerrs;
	    lnerrs = nerrs;
	    nerrs = 0;
	    while (res) {
		  resolv_list_s *cur = res;
		  res = res->next;
		  if (cur->resolve(last))
			delete cur;
		  else {
			nerrs++;
			cur->next = resolv_list;
			resolv_list = cur;
		  }
	    }
	    if (nerrs && last)
		  fprintf(stderr,
			  "compile_cleanup: %d unresolved items\n",
			  nerrs);
      } while (nerrs && !last);

      compile_errors += nerrs;
      for (const auto&entry : indexed_timing_uses) {
            if (entry.second.standalone && entry.second.stream)
                  entry.second.stream->unsupported_consumer = true;
      }
      indexed_timing_uses.clear();
      for (auto&entry : timing_delays) {
            auto*stream = static_cast<vvp_fun_tchk_delay*>(entry.second->fun);
            if (stream->checks.empty()) continue;
            stream->unsupported_consumer |= restricted_timing_sources.count(entry.first) != 0
                                        || setuphold_references.count(entry.first) != 0;
            if (stream->configure_initial()) {
                  yyerror("incompatible shared delayed-data constraints on SETUPHOLD");
                  compile_errors += 1;
            }
      }
      if (!signed_recrem_links.empty() || !setuphold_references.empty()) {
            const auto aliases = aliased_timing_sources();
            for (const auto& link : signed_recrem_links) {
                  auto*rr = static_cast<vvp_fun_tchk_recrem*>(link.net->fun);
                  if ((!link.eligible || !link_signed_recrem(link, aliases)) &&
                      (rr->negative_recovery || rr->negative_removal))
                        rr->approximate_signed();
            }
            prepare_annotatable_setuphold_references(aliases);
      }
      signed_recrem_links.clear();
      setuphold_references.clear();
      timing_delays.clear();
      restricted_timing_sources.clear();
      width_sources.clear();
      period_sources.clear();

      if (verbose_flag) {
	    fprintf(stderr, " ... Removing symbol tables\n");
	    fflush(stderr);
      }

	/* After compile is complete, the vpi symbol table is no
	   longer needed. VPI objects are located by following
	   scopes. */
      delete_symbol_table(sym_vpi);
      sym_vpi = 0;

	/* Don't need the code labels. The instructions have numeric
	   pointers in them, the symbol table is no longer needed. */
      delete_symbol_table(sym_codespace);
      sym_codespace = 0;

      delete_symbol_table(sym_functors);
      sym_functors = 0;

      delete_udp_symbols();

      compile_island_cleanup();
      compile_array_cleanup();

      if (verbose_flag) {
	    fprintf(stderr, " ... Compiletf functions\n");
	    fflush(stderr);
      }

      assert(vpi_mode_flag == VPI_MODE_NONE);
      vpi_mode_flag = VPI_MODE_COMPILETF;

      while (! scheduled_compiletf.empty()) {
	    struct __vpiSysTaskCall*obj = scheduled_compiletf.front();
	    scheduled_compiletf.pop_front();
	    vpip_cur_task = obj;
	    obj->defn->info.compiletf (obj->defn->info.user_data);
	    vpip_cur_task = 0;
      }

      vpi_mode_flag = VPI_MODE_NONE;
}

void compile_vpi_symbol(const char*label, vpiHandle obj)
{
      symbol_value_t val;
      val.ptr = obj;
      sym_set_value(sym_vpi, label, val);
}

/*
 * Initialize the compiler by allocation empty symbol tables and
 * initializing the various address spaces.
 */
void compile_init(void)
{
      sym_vpi = new_symbol_table();

      sym_functors = new_symbol_table();

      sym_codespace = new_symbol_table();
      codespace_init();
}

void compile_load_vpi_module(char*name)
{
      vpip_load_module(name);
      delete[] name;
}

void compile_vpi_time_precision(long pre)
{
      vpip_set_time_precision(pre);
}

/*
 * Convert a Cr string value to double.
 *
 * The format is broken into mantissa and exponent.
 * The exponent in turn includes a sign bit.
 *
 * The mantissa is a 64bit integer value (encoded in hex).
 *
 * The exponent included the sign bit (0x4000) and the binary
 * exponent offset by 0x1000. The actual exponent is the
 * encoded exponent - 0x1000.
 *
 * The real value is sign * (mant ** exp).
 */
static bool crstring_header_test(const char*str)
{
      if ((str[0] != 'C') && (str[0] != 'c'))
	    return false;
      if ((str[1] != 'r') || (str[2] != '<'))
	    return false;

      return true;
}

bool crstring_test(const char*str)
{
      if (!crstring_header_test(str))
	    return false;
      const char*tp = strchr(str, '>');
      if (tp == 0) return false;
      if (tp[1] != 0) return false;

      if ((strspn(str+3, "0123456789abcdefmg")+3) != (size_t)(tp - str))
	  return false;

      return true;
}

double crstring_to_double(const char*label)
{
      assert(crstring_header_test(label));

      const char*cp = label+3;
      assert(*cp == 'm');
      cp += 1;
      char*ep;
      uint64_t mant = strtoull(cp, &ep, 16);
      cp = ep;
      assert(*cp == 'g');
      cp += 1;
      int exp = strtoul(cp, 0, 16);

      double tmp;
      if (mant == 0 && exp == 0x3fff) {
	    tmp = INFINITY;
      } else if (mant == 0 && exp == 0x7fff) {
	    tmp = -INFINITY;
      } else if (exp == 0x3fff) {
	    tmp = nan("");
      } else {
	    double sign = (exp & 0x4000)? -1.0 : 1.0;
	    exp &= 0x1fff;

	    tmp = sign * ldexp((double)mant, exp - 0x1000);
      }

      return tmp;
}

/*
 * Run through the arguments looking for the nodes that are
 * connected to my input ports. For each source functor that I
 * find, connect the output of that functor to the indexed
 * input by inserting myself (complete with the port number in
 * the vvp_ipoint_t) into the list that the source heads.
 *
 * If the source functor is not declared yet, then don't do
 * the link yet. Save the reference to be resolved later.
 *
 * If the source is a constant value, then set the ival of the functor
 * and skip the symbol lookup.
 */

void input_connect(vvp_net_t*fdx, unsigned port, char*label)
{
      vvp_net_ptr_t ifdx = vvp_net_ptr_t(fdx, port);

	/* Is this a vvp_vector4_t constant value? */
      if (c4string_test(label)) {

	    vvp_vector4_t tmp = c4string_to_vector4(label);

	      // Inputs that are constants are scheduled to execute as
	      // soon at the simulation starts. In Verilog, constants
	      // start propagating when the simulation starts, just
	      // like any other signal value. But letting the
	      // scheduler distribute the constant value has the
	      // additional advantage that the constant is not
	      // propagated until the network is fully linked.
	      // For constants that initialise an undriven net, we
	      // schedule execution before time 0, to make sure it
	      // occurs before any sensitive processes are started
	      // or VPI callbacks are executed.
	    if (label[0] == 'c')
		  schedule_init_vector(ifdx, tmp);
	    else
		  schedule_set_vector(ifdx, tmp);

	    free(label);
	    return;
      }

	/* Is this a vvp_vector8_t constant value? */
      if (c8string_test(label)) {

	    vvp_vector8_t tmp = c8string_to_vector8(label);
	    if (label[0] == 'c')
		  schedule_init_vector(ifdx, tmp);
	    else
		  schedule_set_vector(ifdx, tmp);

	    free(label);
	    return;
      }

	/* Handle the Cr<> constant driver, which is a real-value
	   driver. */
      if (crstring_test(label)) {

	    double tmp = crstring_to_double(label);

	    if (label[0] == 'c')
		  schedule_init_vector(ifdx, tmp);
	    else
		  schedule_set_vector(ifdx, tmp);
	    free(label);
	    return;
      }

	/* Handle the general case that this is a label for a node in
	   the vvp net. This arranges for the label to be preserved in
	   a linker list, and linked when the symbol table is
	   complete. */
      postpone_functor_input(ifdx, label);
}

void inputs_connect(vvp_net_t*fdx, unsigned argc, struct symb_s*argv)
{
      if (argc > 4) {
	    std::cerr << "XXXX argv[0] = " << argv[0].text << std::endl;
      }
      assert(argc <= 4);

      for (unsigned idx = 0;  idx < argc;  idx += 1) {

	    input_connect(fdx, idx, argv[idx].text);
      }
}

void wide_inputs_connect(vvp_wide_fun_core*core,
			 unsigned argc, struct symb_s*argv)
{
	/* Create input functors to receive values from the
	   network. These functors pass the data to the core. */
      unsigned input_functors = (argc+3) / 4;
      for (unsigned idx = 0 ;  idx < input_functors ;  idx += 1) {
	    unsigned base = idx*4;
	    unsigned trans = 4;
	    if (base+trans > argc)
		  trans = argc - base;

	    vvp_wide_fun_t*cur = new vvp_wide_fun_t(core, base);
	    vvp_net_t*ptr = new vvp_net_t;
	    ptr->fun = cur;

	    inputs_connect(ptr, trans, argv+base);
      }
}

template <class T_> void make_arith(T_ *arith, char*label,
				    unsigned argc, struct symb_s*argv)
{
      vvp_net_t* ptr = new vvp_net_t;
      ptr->fun = arith;

      define_functor_symbol(label, ptr);
      free(label);

      assert(argc == 2);
      inputs_connect(ptr, argc, argv);

      free(argv);
}

void compile_arith_cast_int(char*label, long width,
                            unsigned argc, struct symb_s*argv)
{
      vvp_arith_cast_int*arith = new vvp_arith_cast_int((unsigned) width);

      vvp_net_t* ptr = new vvp_net_t;
      ptr->fun = arith;

      define_functor_symbol(label, ptr);
      free(label);

      assert(argc == 1);
      inputs_connect(ptr, argc, argv);
      free(argv);
}

void compile_arith_cast_vec2(char*label, long width,
			     unsigned argc, struct symb_s*argv)
{
      vvp_arith_cast_vec2*arith = new vvp_arith_cast_vec2((unsigned) width);

      vvp_net_t* ptr = new vvp_net_t;
      ptr->fun = arith;

      define_functor_symbol(label, ptr);
      free(label);

      assert(argc == 1);
      inputs_connect(ptr, argc, argv);
      free(argv);
}

void compile_arith_cast_real(char*label, bool signed_flag,
                             unsigned argc, struct symb_s*argv)
{
      vvp_arith_cast_real*arith = new vvp_arith_cast_real(signed_flag);

      vvp_net_t* ptr = new vvp_net_t;
      ptr->fun = arith;

      define_functor_symbol(label, ptr);
      free(label);

      assert(argc == 1);
      inputs_connect(ptr, argc, argv);
      free(argv);
}

void compile_arith_abs(char*label, unsigned argc, struct symb_s*argv)
{
      vvp_arith_abs*arith = new vvp_arith_abs;

      vvp_net_t* ptr = new vvp_net_t;
      ptr->fun = arith;

      define_functor_symbol(label, ptr);
      free(label);

      assert(argc == 1);
      inputs_connect(ptr, argc, argv);
      free(argv);
}

void compile_arith_div(char*label, long wid, bool signed_flag,
		       unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    const char *suffix = "";
	    if (signed_flag) suffix = ".s";
	    fprintf(stderr, "%s; .arith/div%s has wrong number of "
	                    "symbols\n", label, suffix);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_arith_div(wid, signed_flag);
      make_arith(arith, label, argc, argv);
}

void compile_arith_div_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s; .arith/divr has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_arith_div_real;
      make_arith(arith, label, argc, argv);
}

void compile_arith_mod(char*label, long wid, bool signed_flag,
		       unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .arith/mod has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_arith_mod(wid, signed_flag);

      make_arith(arith, label, argc, argv);
}

void compile_arith_mod_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s .arith/mod.r has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_arith_mod_real;
      make_arith(arith, label, argc, argv);
}

void compile_arith_mult(char*label, long wid,
			unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .arith/mult has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_arith_mult(wid);
      make_arith(arith, label, argc, argv);
}

void compile_arith_mult_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s .arith/mult.r has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_arith_mult_real;
      make_arith(arith, label, argc, argv);
}


void compile_arith_pow(char*label, long wid, bool signed_flag,
		       unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    const char *suffix = "";
	    if (signed_flag) suffix = ".s";
	    fprintf(stderr, "%s .arith/pow%s has wrong number of "
	                    "symbols\n", label, suffix);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_arith_pow(wid, signed_flag);
      make_arith(arith, label, argc, argv);
}

void compile_arith_pow_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s .arith/pow.r has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_arith_pow_real;
      make_arith(arith, label, argc, argv);
}

void compile_arith_sub(char*label, long wid, unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .arith/sub has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_arith_sub(wid);
      make_arith(arith, label, argc, argv);
}

void compile_arith_sub_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s; .arith/sub.r has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_arith_sub_real;
      make_arith(arith, label, argc, argv);
}

void compile_arith_sum(char*label, long wid, unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .arith/sum has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_arith_sum(wid);
      make_arith(arith, label, argc, argv);
}

void compile_arith_sum_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s .arith/sum.r has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_arith_sum_real;
      make_arith(arith, label, argc, argv);
}

void compile_cmp_eeq(char*label, long wid,
		     unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/eeq has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_eeq(wid);

      make_arith(arith, label, argc, argv);
}

void compile_cmp_nee(char*label, long wid,
		     unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/eeq has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_nee(wid);

      make_arith(arith, label, argc, argv);
}

void compile_cmp_eq(char*label, long wid, unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/eq has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_eq(wid);
      make_arith(arith, label, argc, argv);
}

void compile_cmp_eqx(char*label, long wid, unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/eqx has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_eqx(wid);
      make_arith(arith, label, argc, argv);
}

void compile_cmp_eqz(char*label, long wid, unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/eqz has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_eqz(wid);
      make_arith(arith, label, argc, argv);
}

void compile_cmp_eq_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/eq.r has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_cmp_eq_real;
      make_arith(arith, label, argc, argv);
}

void compile_cmp_ne(char*label, long wid, unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/ne has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_ne(wid);
      make_arith(arith, label, argc, argv);
}

void compile_cmp_ne_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/ne.r has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_cmp_ne_real;
      make_arith(arith, label, argc, argv);
}

void compile_cmp_ge(char*label, long wid, bool signed_flag,
		    unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/ge has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_ge(wid, signed_flag);

      make_arith(arith, label, argc, argv);
}

void compile_cmp_ge_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/ge.r has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_cmp_ge_real;
      make_arith(arith, label, argc, argv);
}

void compile_cmp_gt(char*label, long wid, bool signed_flag,
		    unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/gt has wrong number of symbols\n", label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_gt(wid, signed_flag);

      make_arith(arith, label, argc, argv);
}

void compile_cmp_gt_r(char*label, unsigned argc, struct symb_s*argv)
{
      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/gt.r has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_real_ *arith = new vvp_cmp_gt_real;
      make_arith(arith, label, argc, argv);
}

void compile_cmp_weq(char*label, long wid,
		     unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/weq has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_weq(wid);

      make_arith(arith, label, argc, argv);
}

void compile_cmp_wne(char*label, long wid,
		     unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      if (argc != 2) {
	    fprintf(stderr, "%s .cmp/wne has wrong number of symbols\n",label);
	    compile_errors += 1;
	    return;
      }

      vvp_arith_ *arith = new vvp_cmp_wne(wid);

      make_arith(arith, label, argc, argv);
}


void compile_delay(char*label, unsigned width,
                   vvp_delay_t*delay, struct symb_s arg)
{
      vvp_net_t*net = new vvp_net_t;
      vvp_fun_delay*obj = new vvp_fun_delay(net, width, *delay);
      net->fun = obj;

      delete delay;

      input_connect(net, 0, arg.text);

      define_functor_symbol(label, net);
      free(label);
}

void compile_delay(char*label, unsigned width,
                   unsigned argc, struct symb_s*argv, bool ignore_decay)
{
      vvp_delay_t stub (0, 0, 0);
      if (ignore_decay) stub.set_ignore_decay();
      vvp_net_t*net = new vvp_net_t;
      vvp_fun_delay*obj = new vvp_fun_delay(net, width, stub);
      net->fun = obj;

      inputs_connect(net, argc, argv);
      free(argv);

      define_functor_symbol(label, net);
      free(label);
}

/*
 * Extend nodes.
 */
void compile_extend_signed(char*label, long wid, struct symb_s arg)
{
      assert(wid >= 0);

      vvp_fun_extend_signed*fun = new vvp_fun_extend_signed(wid);
      vvp_net_t*ptr = new vvp_net_t;
      ptr->fun = fun;

      define_functor_symbol(label, ptr);
      free(label);

      input_connect(ptr, 0, arg.text);
}

struct __vpiModPath* compile_modpath(char*label, unsigned width,
                                     struct symb_s drv, struct symb_s dest)
{
      vvp_net_t*net = new vvp_net_t;
      __vpiModPath*modpath = vpip_make_modpath(net);
      vvp_fun_modpath*obj = new vvp_fun_modpath(net, width, modpath);
      net->fun = obj;

      input_connect(net, 0, drv.text);

      define_functor_symbol(label, net);

      resolve_path_terminal(&modpath->path_term_out.expr, dest);

      free(label);

      modpath->modpath = obj;
      return modpath;
}

static struct __vpiModPathSrc*make_modpath_src(struct __vpiModPath*path,
					       char edge_c,
					       const struct symb_s&src,
					       struct numbv_s&vals,
					       bool ifnone)
{
      vvp_fun_modpath*dst = path->modpath;

      vvp_time64_t use_delay[12];
      assert(vals.cnt == 12);
      for (unsigned idx = 0 ; idx < vals.cnt ;  idx += 1) {
	    use_delay[idx] = vals.nvec[idx];
      }

      numbv_clear(&vals);

      vvp_fun_modpath_src*obj = 0;

      int vpi_edge = vpiNoEdge;
      if (edge_c == 0) {
	    obj = new vvp_fun_modpath_src(use_delay);

      } else {
	    bool posedge, negedge;
	    switch (edge_c) {
		case '+':
		  vpi_edge = vpiPosedge;
		  posedge = true;
		  negedge = false;
		  break;
		case '-':
		  vpi_edge = vpiNegedge;
		  posedge = false;
		  negedge = true;
		  break;
#if 0
		case '*':
		  posedge = true;
		  negedge = true;
		  break;
#endif
		default:
		  posedge = false;
		  negedge = false;
		  fprintf(stderr, "Unknown edge identifier %c(%d).\n", edge_c,
		          edge_c);
		  assert(0);
	    }
	    obj = new vvp_fun_modpath_edge(use_delay, posedge, negedge);
      }

      vvp_net_t*net = new vvp_net_t;
      struct __vpiModPathSrc* srcobj = vpip_make_modpath_src(path, net) ;
      vpip_attach_to_current_scope(srcobj);
      net->fun = obj;

	/* Save the vpiEdge directory into the input path term. */
      srcobj->ifnone = ifnone;
      srcobj->path_term_in.edge = vpi_edge;
      input_connect(net, 0, src.text);
      dst->add_modpath_src(obj, ifnone, &srcobj->path_term_in);

      return srcobj;
}

void compile_modpath_src(struct __vpiModPath*dst, char edge_c,
			 const struct symb_s&src,
			 struct numbv_s&vals,
			 const struct symb_s&condit_src,
			 const struct symb_s&path_term_in, const char* key)
{
      struct __vpiModPathSrc*obj =
	    make_modpath_src(dst, edge_c, src, vals, false);
      if (key) obj->sdf_condition = key;
      input_connect(obj->net, 1, condit_src.text);
      resolve_path_terminal(&obj->path_term_in.expr, path_term_in);
}

void compile_modpath_src(struct __vpiModPath*dst, char edge_c,
			 const struct symb_s&src,
			 struct numbv_s&vals,
			 int condit_src,
			 const struct symb_s&path_term_in,
			 bool ifnone)
{
      assert(condit_src == 0);
      struct __vpiModPathSrc*obj =
	    make_modpath_src(dst, edge_c, src, vals, ifnone);
      resolve_path_terminal(&obj->path_term_in.expr, path_term_in);
}

/*
 * A .shift/l statement creates an array of functors for the
 * width. The 0 input is the data vector to be shifted and the 1 input
 * is the amount of the shift. An unconnected shift amount is set to 0.
 */
void compile_shiftl(char*label, long wid, unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      vvp_arith_ *arith = new vvp_shiftl(wid);
      make_arith(arith, label, argc, argv);
}

void compile_shiftr(char*label, long wid, bool signed_flag,
		    unsigned argc, struct symb_s*argv)
{
      assert( wid > 0 );

      vvp_arith_ *arith = new vvp_shiftr(wid, signed_flag);
      make_arith(arith, label, argc, argv);
}

void compile_resolver(char*label, char*type, unsigned argc, struct symb_s*argv)
{
      vvp_net_t*net = new vvp_net_t;

      resolv_core*core = 0;

      if (strcmp(type,"tri") == 0) {
	    core = new resolv_tri(argc, net, vvp_scalar_t(BIT4_Z, 0,0));

      } else if (strcmp(type,"tri0") == 0) {
	    core = new resolv_tri(argc, net, vvp_scalar_t(BIT4_0, 5,5));

      } else if (strcmp(type,"tri1") == 0) {
	    core = new resolv_tri(argc, net, vvp_scalar_t(BIT4_1, 5,5));

      } else if (strcmp(type,"triand") == 0) {
	    core = new resolv_triand(argc, net);

      } else if (strcmp(type,"trior") == 0) {
	    core = new resolv_trior(argc, net);

      } else {
	    fprintf(stderr, "invalid resolver type: %s\n", type);
	    compile_errors += 1;
            delete net;
      }

      if (core) {
	    net->fun = core;
	    define_functor_symbol(label, net);

            for (unsigned base = 0 ;  base < argc ;  base += 4) {
	          unsigned nports = argc - base;
                  if (nports > 4)
                        nports = 4;

                  if (base > 0) {
                        net = new vvp_net_t;
                        net->fun = new resolv_extend(core, base);
                  }
                  inputs_connect(net, nports, argv+base);
            }
      }
      free(type);
      free(label);
      free(argv);
}

void compile_udp_def(int sequ, char *label, char *name,
		     unsigned nin, unsigned init, char **table)
{
      if (sequ) {
	    vvp_bit4_t init4;
	    if (init == 0)
		  init4 = BIT4_0;
	    else if (init == 1)
		  init4 = BIT4_1;
	    else
		  init4 = BIT4_X;

	    vvp_udp_seq_s *u = new vvp_udp_seq_s(label, name, nin, init4);
	    u->compile_table(table);
      } else {
	    vvp_udp_comb_s *u = new vvp_udp_comb_s(label, name, nin);
	    u->compile_table(table);
      }
      free(label);
}

char **compile_udp_table(char **table, char *row)
{
  if (table)
    assert(strlen(*table)==strlen(row));

  char **tt;
  for (tt = table; tt && *tt; tt++) { }
  int n = (tt-table) + 2;

  table = static_cast<char**>(realloc(table, n*sizeof(char*)));
  table[n-2] = row;
  table[n-1] = 0x0;

  return table;
}


/*
 * The parser uses this function to compile and link an executable
 * opcode. I do this by looking up the opcode in the opcode_table. The
 * table gives the operand structure that is acceptable, so I can
 * process the operands here as well.
 */
void compile_code(char*label, char*mnem, comp_operands_t opa)
{
	/* First, I can give the label a value that is the current
	   codespace pointer. Don't need the text of the label after
	   this is done. */
      if (label)
	    compile_codelabel(label);

	/* Lookup the opcode in the opcode table. */
      struct opcode_table_s*op = static_cast<struct opcode_table_s*>
                                            (bsearch(mnem, opcode_table, opcode_count,
                                                     sizeof(struct opcode_table_s),
                                                     &opcode_compare));
      if (op == 0) {
	    yyerror("Invalid opcode");
	    compile_errors += 1;
	    return;
      }

      assert(op);

	/* Build up the code from the information about the opcode and
	   the information from the compiler. */
      vvp_code_t code = codespace_allocate();
      code->opcode = op->opcode;

      if (op->argc != (opa? opa->argc : 0)) {
	    yyerror("operand count");
	    compile_errors += 1;
	    return;
      }

	/* Pull the operands that the instruction expects from the
	   list that the parser supplied. */

      for (unsigned idx = 0 ;  idx < op->argc ;  idx += 1) {

	    switch (op->argt[idx]) {
		case OA_NONE:
		  break;

		case OA_ARR_PTR:
		  if (opa->argv[idx].ltype != L_SYMB) {
			yyerror("operand format");
			break;
		  }

		  compile_array_lookup(code, opa->argv[idx].symb.text);
		  break;

		case OA_BIT1:
		  if (opa->argv[idx].ltype != L_NUMB) {
			yyerror("operand format");
			break;
		  }
		  code->bit_idx[0] = opa->argv[idx].numb;
		  break;

		case OA_BIT2:
		  if (opa->argv[idx].ltype != L_NUMB) {
			yyerror("operand format");
			break;
		  }
		  code->bit_idx[1] = opa->argv[idx].numb;
		  break;

		case OA_CODE_PTR:
		case OA_CODE_PTR2:
		  if (opa->argv[idx].ltype != L_SYMB) {
			yyerror("operand format");
			break;
		  }

		  assert(opa->argv[idx].symb.idx == 0);
		  code_label_lookup(code, opa->argv[idx].symb.text,
				    op->argt[idx]==OA_CODE_PTR2);
		  break;

		case OA_FUNC_PTR:
		    /* The operand is a functor. Resolve the label to
		       a functor pointer, or postpone the resolution
		       if it is not defined yet. */
		  if (opa->argv[idx].ltype != L_SYMB) {
			yyerror("operand format");
			break;
		  }

		  functor_ref_lookup(&code->net, opa->argv[idx].symb.text);
		  break;

		case OA_FUNC_PTR2:
		    /* The operand is a functor. Resolve the label to
		       a functor pointer, or postpone the resolution
		       if it is not defined yet. */
		  if (opa->argv[idx].ltype != L_SYMB) {
			yyerror("operand format");
			break;
		  }

		  functor_ref_lookup(&code->net2, opa->argv[idx].symb.text);
		  break;

		case OA_VEC4_PTR:
		    /* The operand is a vector signal functor. Resolve the label
		       to the associated signal value pointer, or postpone the
		       resolution if the functor is not defined yet. */
		  if (opa->argv[idx].ltype != L_SYMB) {
			yyerror("operand format");
			break;
		  }

		  vec_sig_ref_lookup(&code->sig_val, opa->argv[idx].symb.text);
		  break;

		case OA_WAIT_PTR:
		    /* Resolve the label to its waitable interface, postponing
		       the lookup if the event has not been defined yet. */
		  if (opa->argv[idx].ltype != L_SYMB) {
			yyerror("operand format");
			break;
		  }

		  wait_ref_lookup(&code->wait, opa->argv[idx].symb.text);
		  break;

		case OA_NUMBER:
		  if (opa->argv[idx].ltype != L_NUMB) {
			yyerror("operand format");
			break;
		  }

		  code->number = opa->argv[idx].numb;
		  break;

		case OA_VPI_PTR:
		    /* The operand is a functor. Resolve the label to
		       a functor pointer, or postpone the resolution
		       if it is not defined yet. */
		  if (opa->argv[idx].ltype != L_SYMB) {
			yyerror("operand format");
			break;
		  }

		  compile_vpi_lookup(&code->handle, opa->argv[idx].symb.text);
		  break;

		case OA_STRING:
		  if (opa->argv[idx].ltype != L_STRING) {
			yyerror("operand format");
			break;
		  }

		  code->text = opa->argv[idx].text;
		  break;
	    }
      }

      free(opa);

      free(mnem);
}

void compile_codelabel(char*label)
{
      symbol_value_t val;
      vvp_code_t ptr = codespace_next();

      val.ptr = ptr;
      sym_set_value(sym_codespace, label, val);

      free(label);
}

void compile_file_line(char*label, long file_idx, long lineno,
                       char*description)
{
      if (label) compile_codelabel(label);

	/* Create an instruction in the code space. */
      vvp_code_t code = codespace_allocate();
      code->opcode = &of_FILE_LINE;

	/* Create a vpiHandle that contains the information. */
      code->handle = vpip_build_file_line(description, file_idx, lineno);
      assert(code->handle);

	/* Done with the lexor-allocated name string. */
      delete[] description;
}

void compile_vpi_call(char*label, char*name,
                      bool func_as_task_err, bool func_as_task_warn,
                      long file_idx, long lineno,
                      unsigned argc, vpiHandle*argv,
		      unsigned vec4_stack, unsigned real_stack, unsigned string_stack)
{
      if (label)
	    compile_codelabel(label);

	/* Create an instruction in the code space. */
      vvp_code_t code = codespace_allocate();
      code->opcode = &of_VPI_CALL;

	/* Create a vpiHandle that bundles the call information, and
	   store that handle in the instruction. */
      code->handle = vpip_build_vpi_call(name, 0, 0,
					 0, func_as_task_err, func_as_task_warn,
                                         argc, argv, vec4_stack, real_stack, string_stack,
					 file_idx, lineno);
      if (code->handle == 0)
	    compile_errors += 1;

	/* Done with the lexor-allocated name string. */
      delete[] name;
}

void compile_vpi_func_call(char*label, char*name,
			   int val_type, unsigned val_wid,
			   long file_idx, long lineno,
			   unsigned argc, vpiHandle*argv,
			   unsigned vec4_stack,
			   unsigned real_stack,
			   unsigned string_stack)
{
      if (label)
	    compile_codelabel(label);

	/* Create an instruction in the code space. */
      vvp_code_t code = codespace_allocate();

	/* Gate-level cell models often call $realtime in processes that
	   run on every clock edge. Going through the system function
	   costs a VPI call each time, so compute it directly. The value
	   is in the time units of the module that contains the call, as
	   $realtime returns it. */
      if (val_type == -vpiRealVal && argc == 0 && vec4_stack == 0 &&
          real_stack == 0 && string_stack == 0 &&
          strcmp(name, "$realtime") == 0) {
	    __vpiScope*scope = vpip_peek_current_scope();
	    while (scope && scope->get_type_code() != vpiModule)
		  scope = scope->scope;
	    if (scope) {
		  code->opcode = &of_REALTIME;
		  code->scope = scope;
		  delete[] name;
		  return;
	    }
      }

      code->opcode = &of_VPI_CALL;

	/* Create a vpiHandle that bundles the call information, and
	   store that handle in the instruction. */
      code->handle = vpip_build_vpi_call(name, val_type, val_wid,
					 0, true, false,
                                         argc, argv, vec4_stack, real_stack, string_stack,
					 file_idx, lineno);
      if (code->handle == 0)
	    compile_errors += 1;

	/* Done with the lexor-allocated name string. */
      delete[] name;
}

/*
 * When the parser finds a thread statement, I create a new thread
 * with the start address referenced by the program symbol passed to
 * me.
 */
void compile_thread(char*start_sym, char*flag)
{
      bool push_flag = false;

      symbol_value_t tmp = sym_get_value(sym_codespace, start_sym);
      vvp_code_t pc = reinterpret_cast<vvp_code_t>(tmp.ptr);
      if (pc == 0) {
	    yyerror("unresolved address");
	    return;
      }

      if (flag && (strcmp(flag,"$push") == 0))
	    push_flag = true;

      vthread_t thr = vthread_new(pc, vpip_peek_current_scope());

      if (flag && (strcmp(flag,"$init") == 0))
	    schedule_init_vthread(thr);
      else if (flag && (strcmp(flag,"$final") == 0))
	    schedule_final_vthread(thr);
      else
	    schedule_vthread(thr, 0, push_flag);

      free(start_sym);
      free(flag);
}

void compile_param_logic(char*label, const char*name, char*value, bool signed_flag,
                         bool local_flag,
                         long file_idx, long lineno)
{
      vvp_vector4_t value4 = c4string_to_vector4(value);
      vpiHandle obj = vpip_make_binary_param(name, value4, signed_flag,
                                             local_flag, file_idx, lineno);
      compile_vpi_symbol(label, obj);
      vpip_attach_to_current_scope(obj);

      free(label);
      free(value);
}

void compile_param_string(char*label, const char*name, char*value,
                          bool local_flag,
                          long file_idx, long lineno)
{
	// name and value become owned by vpip_make_string_param
      vpiHandle obj = vpip_make_string_param(name, value, local_flag, file_idx, lineno);
      compile_vpi_symbol(label, obj);
      vpip_attach_to_current_scope(obj);

      free(label);
}

void compile_param_real(char*label, const char*name, char*value,
                        bool local_flag,
                        long file_idx, long lineno)
{
      double dvalue = crstring_to_double(value);
      vpiHandle obj = vpip_make_real_param(name, dvalue, local_flag, file_idx, lineno);
      compile_vpi_symbol(label, obj);
      vpip_attach_to_current_scope(obj);

      free(label);
      free(value);
}

void compile_island(char*label, char*type)
{
      if (strcmp(type,"tran") == 0)
	    compile_island_tran(label);
      else
	    assert(0);

      free(type);
}

/* A missing expression (3) is valid for any of the four evaluation tables.
 * The optional forms use the same 0/1 case equality and 2 bare encoding
 * as the two-event VPI terminal. */
static bool valid_pulse_condition(uint64_t code, uint64_t form)
{
      if (form == 3) return code <= 3;
      return form <= 2 && code == (form == 0 ? 0u : 1u);
}

/* Adapted from the unconditional WIDTH runtime hookup in Leo Moser's
 * timingcheck-width work. The compiler now supplies real declarations. */
void compile_tchk_width(unsigned file_idx, unsigned lineno, char* edge_nm,
                        struct symb_s reference, double limit,
                        double threshold, char* notifier,
                        char* condition, uint64_t condition_code,
                        uint64_t condition_form)
{
      int start_edge = 0;
      if (strcmp(edge_nm, "posedge") == 0) start_edge = 1;
      else if (strcmp(edge_nm, "negedge") == 0) start_edge = -1;
      delete[] edge_nm;
      __vpiScope* scope = vpip_peek_current_scope();
      vvp_time64_t limit_ticks, threshold_ticks;
      if (!start_edge || !valid_pulse_condition(condition_code, condition_form) ||
          !vpip_tchk_delay_to_ticks(limit, scope, limit_ticks) ||
          !vpip_tchk_delay_to_ticks(threshold, scope, threshold_ticks)) {
            yyerror("invalid WIDTH edge/condition or unrepresentable limit/threshold");
            free(reference.text);
            free(notifier);
            free(condition);
            return;
      }

      vvp_net_t* net = new vvp_net_t;
      vvp_fun_tchk_width* fun = new vvp_fun_tchk_width(start_edge,
                                                     limit_ticks, threshold_ticks,
                                                     condition_code);
      net->fun = fun;
      __vpiTchkWidth* obj = new __vpiTchkWidth(scope, file_idx, lineno, fun, condition_form);
      fun->vpi_tchk = obj;
      width_sources[reference.text].push_back(net);
      ++restricted_timing_sources[reference.text].total;
      input_connect(net, 0, strdup(reference.text));
      compile_vpi_lookup(&obj->reference_, reference.text);
      if (*notifier) compile_vpi_lookup(&obj->notifier_, notifier);
      else free(notifier);
      if (condition) compile_vpi_lookup(&obj->condition_, condition);
      vpip_attach_to_current_scope(obj);
}

void compile_tchk_period(unsigned file_idx, unsigned lineno, char* edge_nm,
                        struct symb_s reference, double limit, char* notifier,
                        char* condition, uint64_t condition_code,
                         uint64_t condition_form)
{
      int reference_edge = 0;
      if (strcmp(edge_nm, "posedge") == 0) reference_edge = 1;
      else if (strcmp(edge_nm, "negedge") == 0) reference_edge = -1;
      delete[] edge_nm;
      __vpiScope* scope = vpip_peek_current_scope();
      vvp_time64_t limit_ticks;
      if (!reference_edge || !valid_pulse_condition(condition_code, condition_form) ||
          !vpip_tchk_delay_to_ticks(limit, scope, limit_ticks)) {
            yyerror("invalid PERIOD edge/condition or unrepresentable limit");
            free(reference.text);
            free(notifier);
            free(condition);
            return;
      }

      vvp_net_t* net = new vvp_net_t;
      vvp_fun_tchk_period* fun = new vvp_fun_tchk_period(reference_edge,
                                                     limit_ticks, condition_code);
      net->fun = fun;
      __vpiTchkPeriod* obj = new __vpiTchkPeriod(scope, file_idx, lineno, fun, condition_form);
      fun->vpi_tchk = obj;
      period_sources[reference.text].push_back(net);
      ++restricted_timing_sources[reference.text].total;
      input_connect(net, 0, strdup(reference.text));
      compile_vpi_lookup(&obj->reference_, reference.text);
      if (*notifier) compile_vpi_lookup(&obj->notifier_, notifier);
      else free(notifier);
      if (condition) compile_vpi_lookup(&obj->condition_, condition);
      vpip_attach_to_current_scope(obj);
}


static bool parse_tchk_event_edge(const char* text, int& result)
{
      if (strcmp(text, "posedge") == 0) result = 1;
      else if (strcmp(text, "negedge") == 0) result = -1;
      else if (strcmp(text, "any") == 0) result = 0;
      else return false;
      return true;
}

void compile_tchk_two_event(int kind, unsigned file_idx, unsigned lineno,
                             char* reference_edge_text, struct symb_s reference,
                             char* data_edge_text, struct symb_s data,
                             double limit, char* notifier,
                             char* reference_condition, uint64_t reference_condition_mode,
                             char* data_condition, uint64_t data_condition_mode)
{
      int reference_edge = 0, data_edge = 0;
      bool edges_valid = parse_tchk_event_edge(reference_edge_text, reference_edge)
                      && parse_tchk_event_edge(data_edge_text, data_edge);
      delete[] reference_edge_text;
      delete[] data_edge_text;
      __vpiScope* scope = vpip_peek_current_scope();
      // Condition labels are quoted VVP strings (new[]); deferred VPI lookups
      // take malloc-owned labels. An empty label denotes an unqualified role.
      char* reference_condition_label = reference_condition && *reference_condition
            ? strdup(reference_condition) : nullptr;
      char* data_condition_label = data_condition && *data_condition
            ? strdup(data_condition) : nullptr;
      delete[] reference_condition;
      delete[] data_condition;
      vvp_time64_t limit_ticks;
      if (!edges_valid || reference_condition_mode > 2 || data_condition_mode > 2
          || !vpip_tchk_delay_to_ticks(limit, scope, limit_ticks)) {
            yyerror("invalid two-event timing-check edge or unrepresentable limit");
            free(reference.text);
            free(data.text);
            free(notifier);
            free(reference_condition_label);
            free(data_condition_label);
            return;
      }

      vvp_net_t* net = new vvp_net_t;
      vvp_fun_tchk_two_event* fun = new vvp_fun_tchk_two_event(
            kind, reference_edge, data_edge, limit_ticks,
            reference_condition_mode == 0 ? 0 : 1,
            data_condition_mode == 0 ? 0 : 1);
      fun->data_bit_plus_one = data.idx;
      if (data.idx) indexed_timing_uses[{data.text, data.idx}].standalone = true;
      net->fun = fun;
      __vpiTchkTwoEvent* obj = new __vpiTchkTwoEvent(scope, file_idx, lineno, fun);
      obj->reference_condition_mode_ = reference_condition_mode;
      obj->data_condition_mode_ = data_condition_mode;
      fun->vpi_tchk = obj;
      ++restricted_timing_sources[reference.text].total;
      input_connect(net, 0, strdup(reference.text));
      auto&roles = restricted_timing_sources[data.text];
      ++roles.total;
      if (kind == vpiRecovery || kind == vpiRemoval)
            ++roles.standalone_rr_clocks;
      input_connect(net, 1, strdup(data.text));
      compile_vpi_lookup(&obj->reference_, reference.text);
      resolve_path_terminal(&obj->data_, data);
      if (*notifier) compile_vpi_lookup(&obj->notifier_, notifier);
      else free(notifier);
      if (reference_condition_label)
            compile_vpi_lookup(&obj->reference_condition_, reference_condition_label);
      if (data_condition_label)
            compile_vpi_lookup(&obj->data_condition_, data_condition_label);
      vpip_attach_to_current_scope(obj);
}


static void bind_optional_gate(char* text, vpiHandle& handle, bool& constant)
{
      if (!text) return;
      if (text[0] && text[1] == 0 && strchr("01xz", text[0]))
            constant = text[0] == '1';
      else if (*text)
            compile_vpi_lookup(&handle, strdup(text));
      delete[] text;
}

void compile_tchk_recrem(unsigned file_idx, unsigned lineno,
                            char* reference_edge_text, struct symb_s reference,
                            char* data_edge_text, struct symb_s data,
                            double recovery_limit, double removal_limit, char* notifier,
                            char* reference_condition, uint64_t reference_condition_value,
                            char* data_condition, uint64_t data_condition_value,
                            char* stamp, char* enable)
{
      int reference_edge = 0, data_edge = 0;
      bool edges_valid = parse_tchk_event_edge(reference_edge_text, reference_edge)
                      && parse_tchk_event_edge(data_edge_text, data_edge);
      delete[] reference_edge_text;
      delete[] data_edge_text;
      __vpiScope* scope = vpip_peek_current_scope();
      // Condition labels are quoted VVP strings (new[]); deferred VPI lookups
      // take malloc-owned labels. An empty label denotes an unqualified role.
      char* reference_condition_label = reference_condition && *reference_condition
            ? strdup(reference_condition) : nullptr;
      char* data_condition_label = data_condition && *data_condition
            ? strdup(data_condition) : nullptr;
      delete[] reference_condition;
      delete[] data_condition;
      vvp_time64_t recovery_ticks = 0, removal_ticks = 0;
      const bool recovery_fits = vpip_tchk_delay_to_ticks(std::fabs(recovery_limit), scope, recovery_ticks);
      const bool removal_fits = vpip_tchk_delay_to_ticks(std::fabs(removal_limit), scope, removal_ticks);
      // A finite but unrepresentable negative component can still be
      // approximated at zero while the other component continues checking.
      if (!edges_valid || reference_condition_value > 2 || data_condition_value > 2 ||
          !std::isfinite(recovery_limit) || !std::isfinite(removal_limit) ||
          (!recovery_fits && recovery_limit >= 0) || (!removal_fits && removal_limit >= 0)) {
            delete[] stamp;
            delete[] enable;
            yyerror("invalid RECREM edge or unrepresentable limits");
            ++compile_errors;
            free(reference.text);
            free(data.text);
            free(notifier);
            free(reference_condition_label);
            free(data_condition_label);
            return;
      }

      vvp_net_t* net = new vvp_net_t;
      vvp_fun_tchk_recrem* fun = new vvp_fun_tchk_recrem(
            reference_edge, data_edge, recovery_ticks, removal_ticks,
            reference_condition_value == 0 ? 0 : 1,
            data_condition_value == 0 ? 0 : 1);
      net->fun = fun;
      __vpiTchkRecRem* obj = new __vpiTchkRecRem(scope, file_idx, lineno, fun);
      obj->reference_condition_mode_ = reference_condition_value;
      obj->data_condition_mode_ = data_condition_value;
      fun->vpi_tchk = obj;
      fun->negative_recovery = recovery_limit < 0 && (recovery_ticks || !recovery_fits);
      fun->negative_removal = removal_limit < 0 && (removal_ticks || !removal_fits);
      if (fun->negative_recovery || fun->negative_removal) {
            const auto magnitude = fun->negative_recovery ? recovery_ticks : removal_ticks;
            vvp_time64_t recovered = 0;
            const bool exact = recovery_fits && removal_fits &&
                  vpip_tchk_delay_to_ticks(vpip_time_to_scaled_real(magnitude, scope), scope, recovered) &&
                  recovered == magnitude;
            // The source filename table follows the textual VVP records.
            // Issue a fallback diagnostic only after that table is loaded.
            const bool falling_clock = data_edge == -1 && fun->negative_removal;
            const bool eligible = exact && reference_edge == 1 && (data_edge == 1 || falling_clock) &&
                                  !reference_condition_label && !data_condition_label;
            timing_delay(reference.text);
            timing_delay(data.text);
            signed_recrem_links.push_back({net, reference.text, data.text, eligible, falling_clock});
      } else if (reference_edge == 1 && (data_edge == 1 || data_edge == -1) &&
                 !reference_condition_label && !data_condition_label &&
                 !(stamp && *stamp) && !(enable && *enable)) {
            signed_recrem_links.push_back({net, reference.text, data.text, true, data_edge == -1});
      }
      ++restricted_timing_sources[reference.text].total;
      input_connect(net, 0, strdup(reference.text));
      ++restricted_timing_sources[data.text].total;
      input_connect(net, 1, strdup(data.text));
      compile_vpi_lookup(&obj->reference_, reference.text);
      compile_vpi_lookup(&obj->data_, data.text);
      if (*notifier) compile_vpi_lookup(&obj->notifier_, notifier);
      else free(notifier);
      if (reference_condition_label)
            compile_vpi_lookup(&obj->reference_condition_, reference_condition_label);
      if (data_condition_label)
            compile_vpi_lookup(&obj->data_condition_, data_condition_label);
      bind_optional_gate(stamp, obj->stamp_, obj->stamp_constant_);
      bind_optional_gate(enable, obj->enable_, obj->enable_constant_);
      vpip_attach_to_current_scope(obj);
}


void compile_tchk_setuphold(unsigned file_idx, unsigned lineno,
                            char* reference_edge_text, struct symb_s reference,
                            char* data_edge_text, struct tchk_data_s operand,
                            double setup_limit, double hold_limit, char* notifier,
                            char* reference_condition, uint64_t reference_condition_value,
                            char* data_condition, uint64_t data_condition_value,
                            char* stamp, char* enable)
{
      struct symb_s data = operand.source;
      int reference_edge = 0, data_edge = 0;
      bool edges_valid = parse_tchk_event_edge(reference_edge_text, reference_edge)
                      && parse_tchk_event_edge(data_edge_text, data_edge);
      delete[] reference_edge_text;
      delete[] data_edge_text;
      __vpiScope* scope = vpip_peek_current_scope();
      // Condition labels are quoted VVP strings (new[]); deferred VPI lookups
      // take malloc-owned labels. An empty label denotes an unqualified role.
      char* reference_condition_label = reference_condition && *reference_condition
            ? strdup(reference_condition) : nullptr;
      char* data_condition_label = data_condition && *data_condition
            ? strdup(data_condition) : nullptr;
      delete[] reference_condition;
      delete[] data_condition;
      vvp_time64_t setup_ticks, hold_ticks;
      if (!edges_valid || reference_condition_value > 2 || data_condition_value > 2
          || !vpip_tchk_delay_to_ticks(std::fabs(setup_limit), scope, setup_ticks) ||
          !vpip_tchk_delay_to_ticks(std::fabs(hold_limit), scope, hold_ticks)) {
            delete[] stamp;
            delete[] enable;
            yyerror("invalid SETUPHOLD edge, condition mode or unrepresentable limit");
            compile_errors += 1;
            free(reference.text);
            free(data.text);
            free(operand.bit.text);
            free(notifier);
            free(reference_condition_label);
            free(data_condition_label);
            return;
      }

      if (hold_limit < 0 || setup_limit < 0) {
            auto magnitude = setup_limit < 0 ? setup_ticks : hold_ticks;
            vvp_time64_t recovered = 0;
            if (!vpip_tchk_delay_to_ticks(vpip_time_to_scaled_real(magnitude, scope),
                                          scope, recovered) || recovered != magnitude) {
                  yyerror("negative SETUPHOLD limit cannot be read back exactly");
                  compile_errors += 1;
                  free(reference.text);
                  free(data.text);
                  free(operand.bit.text);
                  free(notifier);
                  free(reference_condition_label);
                  free(data_condition_label);
                  return;
            }
      }
      vvp_net_t* net = new vvp_net_t;
      vvp_fun_tchk_setuphold* fun = new vvp_fun_tchk_setuphold(
            reference_edge, data_edge, setup_ticks, hold_ticks,
            reference_condition_value != 0, data_condition_value != 0);
      net->fun = fun;
      __vpiTchkSetupHold* obj = new __vpiTchkSetupHold(scope, file_idx, lineno, fun);
      obj->reference_condition_mode_ = reference_condition_value;
      obj->data_condition_mode_ = data_condition_value;
      fun->vpi_tchk = obj;
      vvp_net_t*stream_net = timing_delay(data.text);
      auto*stream = static_cast<vvp_fun_tchk_delay*>(stream_net->fun);
      fun->data_transport = stream;
      if (operand.bit.text)
            indexed_timing_uses[{operand.bit.text, operand.bit.idx}].stream = stream;
      fun->negative_setup = setup_limit < 0 && setup_ticks != 0;
      fun->negative_hold = hold_limit < 0 && hold_ticks != 0;
      stream->checks.push_back(fun);
      if (reference_condition_label || data_condition_label) {
            if (!reference_edge || !data_edge) stream->unsupported_consumer = true;
            ++restricted_timing_sources[reference.text].total;
      }
      if ((stamp && *stamp) || (enable && *enable)) {
            stream->unsupported_consumer = true;
            ++restricted_timing_sources[reference.text].total;
      }
      setuphold_references[reference.text].push_back(net);
      stream_net->link(vvp_net_ptr_t(net, 2));
      input_connect(net, 0, strdup(reference.text));
      input_connect(net, 1, strdup(data.text));
      compile_vpi_lookup(&obj->reference_, reference.text);
      compile_vpi_lookup(&obj->data_, data.text);
      if (operand.bit.text) resolve_path_terminal(&obj->data_bit_, operand.bit);
      if (*notifier) compile_vpi_lookup(&obj->notifier_, notifier);
      else free(notifier);
      if (reference_condition_label)
            compile_vpi_lookup(&obj->reference_condition_, reference_condition_label);
      if (data_condition_label)
            compile_vpi_lookup(&obj->data_condition_, data_condition_label);
      bind_optional_gate(stamp, obj->stamp_, obj->stamp_constant_);
      bind_optional_gate(enable, obj->enable_, obj->enable_constant_);
      vpip_attach_to_current_scope(obj);
}
