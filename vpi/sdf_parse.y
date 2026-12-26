
%{
#include <limits.h>
/*
 * Copyright (c) 1998-2026 Stephen Williams (steve@icarus.com)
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

extern int sdflex(void);
# include  "vpi_user.h"
# include  "sdf_parse_priv.h"
# include  "sdf_priv.h"
# include  <stdio.h>
# include  <string.h>
# include  <stdlib.h>
# include  "ivl_alloc.h"

static void yyerror(struct sdf_parse_progress*progress, const char*msg);

/* Each delay block selects its INTERCONNECT update mode before its entries
   are reduced. A following ABSOLUTE block restores replacement semantics. */
bool sdf_increment;

/* Decode a local name in place. Hierarchical names retain their escapes
   until sys_sdf.c splits them into individual components. */
static char* unescape_identifier(char*text)
{
      char*src = text;
      char*dst = text;
      while (*src) {
	    if (*src == '\\') src += 1;
	    *dst++ = *src++;
      }
      *dst = 0;
      return text;
}

/* Convert an SDF (TIMESCALE <number> <unit>) entry into seconds. The unit is
   one of s, ms, us, ns, ps or fs, and IEEE 1497 restricts the number to 1, 10
   or 100. */
static void set_timescale(double mult, const char*unit, int lineno)
{
      double base;
      if      (strcmp(unit, "s")  == 0) base = 1.0;
      else if (strcmp(unit, "ms") == 0) base = 1.0e-3;
      else if (strcmp(unit, "us") == 0) base = 1.0e-6;
      else if (strcmp(unit, "ns") == 0) base = 1.0e-9;
      else if (strcmp(unit, "ps") == 0) base = 1.0e-12;
      else if (strcmp(unit, "fs") == 0) base = 1.0e-15;
      else {
	    vpi_printf("SDF ERROR: %s:%d: Unknown TIMESCALE unit \"%s\"; "
	               "assuming 1ns.\n", sdf_parse_path, lineno, unit);
	    sdf_set_timescale(1.0, 1.0e-9);
	    return;
      }
      if (mult != 1.0 && mult != 10.0 && mult != 100.0)
	    vpi_printf("SDF WARNING: %s:%d: TIMESCALE multiplier %g is not 1, 10 "
	               "or 100.\n", sdf_parse_path, lineno, mult);
      sdf_set_timescale(mult, base);
}

/* The hierarchy production preserves escaped characters and joins components
   with an unescaped dot. A local condition may itself contain an escaped dot;
   do not turn an unsupported hierarchical condition into that local name. */
static char* local_condition_name(char*text)
{
      const char*cp;
      for (cp = text; *cp; cp += 1) {
            if (*cp == '\\' && cp[1]) cp += 1;
            else if (*cp == '.') {
                  free(text);
                  return 0;
            }
      }
      return unescape_identifier(text);
}

/* Preserve the operator as well as the local name. An escaped identifier
   such as \!E has no leading space in its key. */
static struct sdf_cond_expr_s condition_unary(char op, struct sdf_cond_expr_s arg)
{
      struct sdf_cond_expr_s result = {SDF_COND_UNSUPPORTED, 0, 0};
      if (arg.kind == SDF_COND_NAME) {
            size_t len = strlen(arg.key);
            if (len <= (size_t)-1 - 3 && (result.key = malloc(len + 3))) {
                  result.key[0] = ' ';
                  result.key[1] = op;
                  memcpy(result.key + 2, arg.key, len + 1);
                  result.kind = SDF_COND_INVERTED_NAME;
            }
      }
      free(arg.key);
      return result;
}

/* Match the compiler's source identity without evaluating the condition.
   Leading space distinguishes expression keys from all identifier names.
   Length-delimited names and binary nodes preserve operand order and grouping.
   This helper consumes both input keys, including on unsupported expressions. */
static struct sdf_cond_expr_s condition_binary(char op,
                                              struct sdf_cond_expr_s left,
                                              struct sdf_cond_expr_s right)
{
      struct sdf_cond_expr_s result = {SDF_COND_UNSUPPORTED, 0, 0};
      if ((op == 'e' || op == 'c') && left.kind == SDF_COND_NAME
          && right.kind == SDF_COND_CONSTANT) {
            char length[3*sizeof(size_t)+1];
            size_t name_len = strlen(left.key);
            size_t length_len;
            sprintf(length, "%zu", name_len);
            length_len = strlen(length);
            if (name_len <= (size_t)-1 - length_len - 5) {
                  result.key = malloc(name_len + length_len + 5);
                  if (result.key) {
                        sprintf(result.key, " %c%s:%s%c", op == 'c' ? 'C' : 'E', length, left.key,
                                right.value ? '1' : '0');
                        result.kind = SDF_COND_EXPRESSION;
                  }
            }
      } else if ((op == 'a' || op == 'o') && left.kind == SDF_COND_EXPRESSION
                 && right.kind == SDF_COND_EXPRESSION) {
            size_t left_len = strlen(left.key);
            size_t right_len = strlen(right.key);
            if (right_len <= (size_t)-1 - 3
                && left_len <= (size_t)-1 - right_len - 3) {
                  result.key = malloc(left_len + right_len + 3);
                  if (result.key) {
                        memcpy(result.key, op == 'o' ? " O" : " A", 2);
                        memcpy(result.key + 2, left.key, left_len);
                        memcpy(result.key + 2 + left_len, right.key, right_len + 1);
                        result.kind = SDF_COND_EXPRESSION;
                  }
            }
      }
      free(left.key);
      free(right.key);
      return result;
}

/* Consume the raw name before decoding escapes, preserving the distinction
   between local escaped names and unsupported hierarchical/selected names. */
static struct sdf_tchk_condition_s timing_condition(
      struct interconnect_port_s port, enum sdf_tchk_cond_kind kind)
{
      struct sdf_tchk_condition_s result = {kind, 0, 0};
      if (port.has_index || kind == SDF_TCHK_COND_UNSUPPORTED) {
            free(port.name);
      } else {
            result.name = local_condition_name(port.name);
      }
      if (!result.name) result.kind = SDF_TCHK_COND_UNSUPPORTED;
      return result;
}

/* This is the hierarchy separator to use. */
char sdf_use_hchar = '.';

static void warn_timing_check_logical_not(const char* kind, int line)
{
      vpi_printf("SDF WARNING: %s:%d: %s COND uses unsupported logical '!'. "
                 "It cannot match a standard SystemVerilog specify timing-check condition.\n",
                 sdf_parse_path, line, kind);
}

%}

%union {
      struct sdf_path_port path_port;
      unsigned long int_val;
      double real_val;
      char*  string_val;

      struct sdf_delay_s delay;
      struct port_with_edge_s port_with_edge;
      struct sdf_tchk_port_s tchk_port;
      struct sdf_tchk_condition_s tchk_condition;
      struct sdf_delval_list_s delval_list;
      struct interconnect_port_s interconnect_port;
      struct sdf_cond_expr_s condition;
};

%token K_ABSOLUTE K_CELL K_CELLTYPE K_COND K_CONDELSE K_DATE K_DELAYFILE
%token K_DELAY K_DESIGN K_DIVIDER K_HOLD K_INCREMENT K_INSTANCE
%token K_INTERCONNECT K_IOPATH K_NEGEDGE K_PATHPULSE K_PATHPULSEPERCENT
%token K_PERIOD K_POSEDGE K_PROCESS K_PROGRAM
%token K_RECREM K_RECOVERY K_REMOVAL K_SDFVERSION K_SETUP K_SETUPHOLD
%token K_TEMPERATURE K_TIMESCALE K_TIMINGCHECK K_VENDOR K_VERSION
%token K_VOLTAGE K_WIDTH
%token K_01 K_10 K_0Z K_Z1 K_1Z K_Z0
%token K_EQ K_NE K_CEQ K_CNE K_LOGICAL_ONE K_LOGICAL_ZERO
%token K_LAND K_LOR

%token HCHAR
%token <string_val> QSTRING IDENTIFIER
%token <real_val> REAL_NUMBER
%token <int_val> INTEGER

%type <condition> conditional_port_expr
%destructor { free($$.key); } conditional_port_expr
%type <int_val> scalar_constant equality_operator
%type <tchk_condition> timing_check_condition
%destructor { free($$.name); } timing_check_condition
%type <tchk_port> scalar_port_tchk
%destructor { free($$.port.string_val); free($$.condition.name); } scalar_port_tchk
%type <string_val> celltype
%type <string_val> cell_instance
%type <string_val> hierarchical_identifier
%destructor { free($$); } celltype cell_instance hierarchical_identifier IDENTIFIER QSTRING
%type <string_val> port port_instance

%type <interconnect_port> port_interconnect

%type <real_val> signed_real_number
%type <delay> delval rvalue_opt rvalue rtriple signed_real_number_opt

%type <int_val> edge_identifier cond_edge_start cond_edge_identifier
%type <port_with_edge> scalar_tchk_port_spec local_tchk_terminal
%type <path_port> path_port port_spec
%destructor { free($$.name); } path_port port_spec
%destructor { free($$.string_val); } scalar_tchk_port_spec local_tchk_terminal

%type <delval_list> delval_list

%parse-param {struct sdf_parse_progress*progress}

%left K_LOR
%left K_LAND
%left K_EQ K_NE K_CEQ K_CNE
%precedence '~' '!'

%%

source_file
  : '(' K_DELAYFILE sdf_header_list cell_list ')'
  | '(' K_DELAYFILE error ')'
      { vpi_printf("SDF ERROR: %s:%d: Invalid DELAYFILE format\n",
	           sdf_parse_path, @2.first_line);
      }
  ;

sdf_header_list
  : sdf_header_list sdf_header_item
  | sdf_header_item
  ;

sdf_header_item
  : sdfversion
  | design_name
  | date
  | vendor
  | program_name
  | program_version
  | hierarchy_divider
  | voltage
  | process
  | temperature
  | time_scale
  ;

sdfversion
  : '(' K_SDFVERSION QSTRING ')'
      { if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Version: %s\n",
	                 sdf_parse_path, @2.first_line, $3);
	}
	free($3);
      }
  ;

design_name
  : '(' K_DESIGN QSTRING ')'
      { if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Design: %s\n",
	                 sdf_parse_path, @2.first_line, $3);
	}
	free($3);
      }
  ;

date
  : '(' K_DATE QSTRING ')'
      { if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Date: %s\n",
	                 sdf_parse_path, @2.first_line, $3);
	}
	free($3);
      }
  ;

vendor
  : '(' K_VENDOR QSTRING ')'
      { if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Vendor: %s\n",
	                 sdf_parse_path, @2.first_line, $3);
	}
	free($3);
      }
  ;

program_name
  : '(' K_PROGRAM QSTRING ')'
      { if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Program: %s\n",
	                 sdf_parse_path, @2.first_line, $3);
	}
	free($3);
      }
  ;

program_version
  : '(' K_VERSION QSTRING ')'
      { if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Program Version: %s\n",
	                 sdf_parse_path, @2.first_line, $3);
	}
	free($3);
      }
  ;

hierarchy_divider
  : '(' K_DIVIDER '.' ')'
      { sdf_use_hchar = '.';
	if (sdf_flag_inform) vpi_printf("SDF INFO: %s:%d: Divider: \"%c\"\n",
	                                sdf_parse_path, @1.first_line, sdf_use_hchar);
      }
  | '(' K_DIVIDER '/' ')'
      { sdf_use_hchar = '/';
	if (sdf_flag_inform) vpi_printf("SDF INFO: %s:%d: Divider: \"%c\"\n",
	                                sdf_parse_path, @1.first_line, sdf_use_hchar);
      }
  | '(' K_DIVIDER HCHAR ')'
      { /* sdf_use_hchar no-change */
	if (sdf_flag_inform) vpi_printf("SDF INFO: %s:%d: Divider: \"%c\"\n",
	                                sdf_parse_path, @1.first_line, sdf_use_hchar);
      }
  ;

voltage
  : '(' K_VOLTAGE rtriple ')'
      { /* The value must be defined. */
	if (! $3.defined) {
	      vpi_printf("SDF ERROR: %s:%d: Chosen value not defined.\n",
	                 sdf_parse_path, @1.first_line);
	} else if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Voltage: %f\n",
	                 sdf_parse_path, @2.first_line, $3.value);
	}
      }
  | '(' K_VOLTAGE signed_real_number ')'
      { if (sdf_flag_inform) vpi_printf("SDF INFO: %s:%d: Voltage: %f\n",
	                                sdf_parse_path, @2.first_line, $3);
      }
  ;

process
  : '(' K_PROCESS QSTRING ')'
      { if (sdf_flag_inform) vpi_printf("SDF INFO: %s:%d: Process: %s\n",
	                                sdf_parse_path, @2.first_line, $3);
	free($3);
      }
  ;

temperature
  : '(' K_TEMPERATURE rtriple ')'
      { /* The value must be defined. */
	if (! $3.defined) {
	      vpi_printf("SDF ERROR: %s:%d: Chosen value not defined.\n",
	                 sdf_parse_path, @1.first_line);
	} else if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Temperature: %f\n",
	                 sdf_parse_path, @2.first_line, $3.value);
	}
      }
  | '(' K_TEMPERATURE signed_real_number ')'
      { if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: Temperature: %f\n",
	                 sdf_parse_path, @2.first_line, $3);
	}
      }
  ;

time_scale
  : '(' K_TIMESCALE REAL_NUMBER IDENTIFIER ')'
      { unescape_identifier($4);
	if (sdf_flag_inform) vpi_printf("SDF INFO: %s:%d: Timescale: %f%s\n",
	                                sdf_parse_path, @2.first_line, $3, $4);
	set_timescale($3, $4, @2.first_line);
	free($4);
      }
  | '(' K_TIMESCALE INTEGER IDENTIFIER ')'
      { unescape_identifier($4);
	if (sdf_flag_inform) vpi_printf("SDF INFO: %s:%d: Timescale: %lu%s\n",
	                                sdf_parse_path, @2.first_line, $3, $4);
	set_timescale((double)$3, $4, @2.first_line);
	free($4);
      }
  ;

cell_list
  : cell_list cell
  | cell
  ;

cell
  : '(' K_CELL cell_header timing_spec_list_opt ')'
  | '(' K_CELL error ')'
      { vpi_printf("SDF ERROR: %s:%d: Syntax error in CELL\n",
		   sdf_parse_path, @2.first_line); }
  ;

cell_header
  : celltype cell_instance
      { progress->last_instance_line = @2.first_line;
        sdf_select_instance($1, $2, @2.first_line);
        free($1);
        free($2);
      }
  | celltype '(' K_INSTANCE error ')'
      { vpi_printf("SDF ERROR: %s:%d: Invalid/malformed INSTANCE argument\n",
                   sdf_parse_path, @3.first_line);
        /* Keep parsing this CELL without selecting the annotation scope. */
        sdf_clear_instance();
        free($1);
      }
  ;

celltype
  : '(' K_CELLTYPE QSTRING ')'
      { $$ = $3; }
  ;

cell_instance
  : '(' K_INSTANCE hierarchical_identifier ')'
      { $$ = $3; }
  | '(' K_INSTANCE ')'
      { $$ = strdup(""); }
  | '(' K_INSTANCE '*' ')'
      { $$ = 0; }
  ;

timing_spec_list_opt
  : /* Empty */
  | timing_spec_list_opt timing_spec
  ;

timing_spec
  : '(' K_DELAY deltype_list ')'
  | '(' K_DELAY error ')'
      { vpi_printf("SDF ERROR: %s:%d: Syntax error in CELL DELAY SPEC\n",
	           sdf_parse_path, @2.first_line); }
  | '(' K_TIMINGCHECK tchk_def_list ')'
  | '(' K_TIMINGCHECK error ')'
      { vpi_printf("SDF ERROR: %s:%d: Syntax error in TIMINGCHECK SPEC\n",
	           sdf_parse_path, @2.first_line); }
  ;

deltype_list
  : deltype_list deltype
  | deltype
  ;

deltype
  : '(' K_PATHPULSE input_output_path_opt rvalue rvalue_opt ')'
  | '(' K_PATHPULSEPERCENT input_output_path_opt rvalue rvalue_opt ')'
  | '(' K_ABSOLUTE { sdf_increment = false; } del_def_list ')'
  | '(' K_INCREMENT { sdf_increment = true; } del_def_list ')'
  | '(' error ')'
    { vpi_printf("SDF ERROR: %s:%d: Invalid/malformed delay type\n",
	         sdf_parse_path, @1.first_line); }
  ;

del_def_list
  : del_def_list del_def
  | del_def
  ;

del_def
  : '(' K_IOPATH port_spec path_port delval_list ')'
      { sdf_cond_iopath_delays(NULL, false, $3, $4, &$5, @2.first_line);
	free($3.name);
	free($4.name);
      }
  | '(' K_IOPATH error ')'
      { vpi_printf("SDF ERROR: %s:%d: Invalid/malformed IOPATH\n",
	           sdf_parse_path, @2.first_line); }
  | '(' K_COND conditional_port_expr
    '(' K_IOPATH port_spec path_port delval_list ')' ')'
      { if ($3.key)
            sdf_cond_iopath_delays($3.key, false, $6, $7, &$8, @2.first_line);
        else if (sdf_flag_warning) vpi_printf("SDF WARNING: %s:%d: "
                                             "COND not supported.\n",
                                             sdf_parse_path, @2.first_line);
        free($3.key); free($6.name); free($7.name);
      }
  | '(' K_COND QSTRING conditional_port_expr
    '(' K_IOPATH port_spec path_port delval_list ')' ')'
      { if ($4.key)
            sdf_cond_iopath_delays($4.key, false, $7, $8, &$9, @2.first_line);
        else if (sdf_flag_warning) vpi_printf("SDF WARNING: %s:%d: "
                                             "COND not supported.\n",
                                             sdf_parse_path, @2.first_line);
        free($4.key); free($7.name); free($8.name); free($3);
      }
  | '(' K_COND error ')'
      { vpi_printf("SDF ERROR: %s:%d: Invalid/malformed COND\n",
	           sdf_parse_path, @2.first_line); }
  | '(' K_CONDELSE '(' K_IOPATH port_spec path_port delval_list ')' ')'
      { if (sdf_increment)
              vpi_printf("SDF WARNING: %s:%d: INCREMENT CONDELSE is not supported.\n",
                         sdf_parse_path, @2.first_line);
        else
              sdf_cond_iopath_delays(0, true, $5, $6, &$7, @2.first_line);
	free($5.name);
	free($6.name);
      }
  | '(' K_CONDELSE error ')'
      { vpi_printf("SDF ERROR: %s:%d: Invalid/malformed CONDELSE\n",
	           sdf_parse_path, @2.first_line); }
  /* | '(' K_INTERCONNECT port_instance port_instance delval_list ')' */
  | '(' K_INTERCONNECT port_interconnect port_interconnect delval_list ')'
      { if (sdf_flag_inform) {
	      vpi_printf("SDF INFO: %s:%d: INTERCONNECT with "
	                 "port1 = %s index = %lu, port2 = %s index = %lu\n",
	                 sdf_parse_path, @2.first_line, $3.name, $3.index, $4.name, $4.index);
	}
	sdf_interconnect_delays($3, $4, &$5, sdf_increment, @2.first_line);
	free($3.name);
	free($4.name);
      }
  | '(' K_INTERCONNECT error ')'
      { vpi_printf("SDF ERROR: %s:%d: Invalid/malformed INTERCONNECT\n",
	           sdf_parse_path, @2.first_line);
      }
  ;

tchk_def_list
  : tchk_def_list tchk_def
  | tchk_def
  ;

  /* The matcher for each check type receives the source condition on each event. */
tchk_def
  : '(' K_SETUP scalar_port_tchk scalar_port_tchk rvalue ')'
      { sdf_two_event_limits(vpiSetup, $3, $4, $5, @2.first_line);
        free($3.port.string_val); free($3.condition.name);
        free($4.port.string_val); free($4.condition.name);
      }
  | '(' K_HOLD scalar_port_tchk scalar_port_tchk rvalue ')'
      { sdf_two_event_limits(vpiHold, $3, $4, $5, @2.first_line);
        free($3.port.string_val); free($3.condition.name);
        free($4.port.string_val); free($4.condition.name);
      }
  | '(' K_SETUPHOLD scalar_port_tchk scalar_port_tchk rvalue rvalue ')'
      { sdf_setuphold_limits($3, $4, $5, $6, @2.first_line);
        free($3.port.string_val); free($3.condition.name);
        free($4.port.string_val); free($4.condition.name);
      }
  | '(' K_RECOVERY scalar_port_tchk scalar_port_tchk rvalue ')'
      { sdf_two_event_limits(vpiRecovery, $3, $4, $5, @2.first_line);
        free($3.port.string_val); free($3.condition.name);
        free($4.port.string_val); free($4.condition.name);
      }
  | '(' K_RECREM scalar_port_tchk scalar_port_tchk rvalue rvalue ')'
      { sdf_recrem_limits($3, $4, $5, $6, @2.first_line);
        free($3.port.string_val); free($3.condition.name);
        free($4.port.string_val); free($4.condition.name);
      }
  | '(' K_REMOVAL scalar_port_tchk scalar_port_tchk rvalue ')'
      { sdf_two_event_limits(vpiRemoval, $3, $4, $5, @2.first_line);
        free($3.port.string_val); free($3.condition.name);
        free($4.port.string_val); free($4.condition.name);
      }
  | '(' K_WIDTH scalar_port_tchk rvalue ')'
      { if ($3.condition.logical_not_line)
              warn_timing_check_logical_not("WIDTH", $3.condition.logical_not_line);
        else
              sdf_width_limits($3, $4, @2.first_line);
        free($3.port.string_val); free($3.condition.name);
      }
  | '(' K_PERIOD scalar_port_tchk rvalue ')'
      { if ($3.condition.logical_not_line)
              warn_timing_check_logical_not("PERIOD", $3.condition.logical_not_line);
        else
              sdf_period_limits($3, $4, @2.first_line);
        free($3.port.string_val); free($3.condition.name);
      }
  ;

/* Retain raw escapes until the local-name/hierarchy check has run. */
local_tchk_terminal
  : hierarchical_identifier
      { $$ = (struct port_with_edge_s){vpiNoEdge, local_condition_name($1), false, 0}; }
  | hierarchical_identifier '[' INTEGER ']'
      { if ($3 > INT_MAX) { free($1); vpi_printf("SDF ERROR: timing-check index out of range\n"); YYERROR; }
        $$ = (struct port_with_edge_s){vpiNoEdge, local_condition_name($1), true, (int)$3}; }
  | hierarchical_identifier '[' '-' INTEGER ']'
      { if ($4 > (unsigned long)INT_MAX+1) { free($1); vpi_printf("SDF ERROR: timing-check index out of range\n"); YYERROR; }
        int index = $4 ? -((int)($4-1))-1 : 0;
        $$ = (struct port_with_edge_s){vpiNoEdge, local_condition_name($1), true, index}; }
  ;

scalar_tchk_port_spec
  : local_tchk_terminal { $$ = $1; }
  | cond_edge_start local_tchk_terminal ')'
      { $$ = $2; $$.vpi_edge = $1;
        if ($1 == vpiNoEdge) { free($$.string_val); $$.string_val = 0; } }
  ;

scalar_port_tchk
  : scalar_tchk_port_spec
      { $$.port = $1;
        $$.condition = (struct sdf_tchk_condition_s){SDF_TCHK_COND_NONE, 0, 0}; }
  | cond_edge_start timing_check_condition scalar_tchk_port_spec ')'
      { $$.port = $3; $$.condition = $2;
        if ($1 != vpiNoEdge) {
              $$.condition.kind = SDF_TCHK_COND_UNSUPPORTED;
              $$.condition.logical_not_line = 0;
        } }
  | cond_edge_start QSTRING timing_check_condition scalar_tchk_port_spec ')'
      { $$.port = $4; $$.condition = $3; free($2);
        if ($1 != vpiNoEdge) {
              $$.condition.kind = SDF_TCHK_COND_UNSUPPORTED;
              $$.condition.logical_not_line = 0;
        } }
  ;

cond_edge_start
  : '(' { start_edge_id(1); } cond_edge_identifier { stop_edge_id(); $$ = $3; }
  ;

cond_edge_identifier
  : K_POSEDGE { $$ = vpiPosedge; }
  | K_NEGEDGE { $$ = vpiNegedge; }
  | K_01 { $$ = vpiEdge01; }
  | K_10 { $$ = vpiEdge10; }
  | K_0Z { $$ = vpiEdge0x; }
  | K_Z1 { $$ = vpiEdgex1; }
  | K_1Z { $$ = vpiEdge1x; }
  | K_Z0 { $$ = vpiEdgex0; }
  | K_COND { $$ = vpiNoEdge; }
  ;

timing_check_condition
  : port_interconnect
      { $$ = timing_condition($1, SDF_TCHK_COND_BARE); }
  | '~' port_interconnect
      { $$ = timing_condition($2, SDF_TCHK_COND_UNSUPPORTED); }
  | '!' port_interconnect
      { $$ = timing_condition($2, SDF_TCHK_COND_UNSUPPORTED);
        $$.logical_not_line = @1.first_line; }
  | port_interconnect equality_operator scalar_constant
      { $$ = timing_condition($1, $2 == K_CEQ
              ? ($3 ? SDF_TCHK_COND_EQ1 : SDF_TCHK_COND_EQ0)
              : SDF_TCHK_COND_UNSUPPORTED); }
  ;

  /* This is not complete! */
conditional_port_expr
  : hierarchical_identifier
      { $$.key = local_condition_name($1);
        $$.kind = $$.key ? SDF_COND_NAME : SDF_COND_UNSUPPORTED;
        $$.value = 0;
      }
  | scalar_constant
      { $$.kind = SDF_COND_CONSTANT; $$.key = 0; $$.value = $1; }
  | '(' conditional_port_expr ')' { $$ = $2; }
  | '~' conditional_port_expr { $$ = condition_unary('~', $2); }
  | '!' conditional_port_expr { $$ = condition_unary('!', $2); }
  | conditional_port_expr K_LAND conditional_port_expr { $$ = condition_binary('a', $1, $3); }
  | conditional_port_expr K_LOR conditional_port_expr { $$ = condition_binary('o', $1, $3); }
  | conditional_port_expr K_EQ conditional_port_expr { $$ = condition_binary('e', $1, $3); }
  | conditional_port_expr K_NE conditional_port_expr { $$ = condition_binary(0, $1, $3); }
  | conditional_port_expr K_CEQ conditional_port_expr { $$ = condition_binary('c', $1, $3); }
  | conditional_port_expr K_CNE conditional_port_expr { $$ = condition_binary(0, $1, $3); }
  ;

equality_operator
  : K_EQ { $$ = K_EQ; }
  | K_NE { $$ = K_NE; }
  | K_CEQ { $$ = K_CEQ; }
  | K_CNE { $$ = K_CNE; }
  ;

scalar_constant
  : K_LOGICAL_ONE { $$ = 1; }
  | K_LOGICAL_ZERO { $$ = 0; }
  ;

input_output_path_opt
  : input_output_path
  |
  ;

input_output_path
  : port_instance port_instance
  ;

path_port
  : hierarchical_identifier
      { $$ = (struct sdf_path_port){unescape_identifier($1), false, 0, vpiNoEdge}; }
  | hierarchical_identifier '[' INTEGER ']'
      { if ($3 > INT_MAX) { free($1); vpi_printf("SDF ERROR: IOPATH bit index out of range\n"); YYERROR; }
        $$ = (struct sdf_path_port){unescape_identifier($1), true, (int)$3, vpiNoEdge}; }
  | hierarchical_identifier '[' '-' INTEGER ']'
      { if ($4 > (unsigned long)INT_MAX+1) { free($1); vpi_printf("SDF ERROR: IOPATH bit index out of range\n"); YYERROR; }
        int index = $4 ? -((int)($4-1))-1 : 0;
        $$ = (struct sdf_path_port){unescape_identifier($1), true, index, vpiNoEdge}; }
  ;

port_spec
  : path_port { $$ = $1; }
  | '(' {start_edge_id(0);} edge_identifier {stop_edge_id();} path_port ')'
      { $$ = $5; $$.edge = $3; }
  ;

port_instance
  : port { $$ = $1; }
  ;

port
  : hierarchical_identifier
      { $$ = unescape_identifier($1); }
    /* | hierarchical_identifier '[' INTEGER ']' */
  ;

port_interconnect
  : hierarchical_identifier
      { struct interconnect_port_s tmp = {$1, false, 0};
	$$ = tmp;
      }
  | hierarchical_identifier '[' INTEGER ']'
      { $$ = (struct interconnect_port_s){$1, true, $3}; }
  ;

edge_identifier
  : K_POSEDGE { $$ = vpiPosedge; }
  | K_NEGEDGE { $$ = vpiNegedge; }
  | K_01      { $$ = vpiEdge01; }
  | K_10      { $$ = vpiEdge10; }
  | K_0Z      { $$ = vpiEdge0x; }
  | K_Z1      { $$ = vpiEdgex1; }
  | K_1Z      { $$ = vpiEdge1x; }
  | K_Z0      { $$ = vpiEdgex0; }
  ;

delval_list
  : delval_list delval
      { int idx;
	$$.count = $1.count;
	for (idx = 0 ; idx < $$.count ; idx += 1)
	      $$.val[idx] = $1.val[idx];
// Is this correct?
	if ($$.count < 12) {
	      $$.val[$$.count] = $2;
	      $$.count += 1;
	}
      }
  | delval
      { $$.count = 1;
	$$.val[0] = $1;
      }
  ;

delval
  : rvalue
      { $$ = $1; }
  | '(' rvalue rvalue ')'
      { $$ = $2;
	vpi_printf("SDF WARNING: %s:%d: Pulse rejection limits ignored\n",
		   sdf_parse_path, @3.first_line);
      }
  | '(' rvalue rvalue rvalue ')'
      { $$ = $2;
	vpi_printf("SDF WARNING: %s:%d: Pulse rejection limits ignored\n",
		   sdf_parse_path, @3.first_line);
      }
  ;

rvalue_opt
  : /* When missing. */
      { $$.value = 0.0;
	$$.defined = 0;
      }
  | rvalue
  ;

rvalue
  : '(' signed_real_number ')'
      { $$.defined = 1;
        $$.value = $2; }
  | '(' rtriple ')'
      { $$ = $2; }
  | '(' ')'
      { $$.defined = 0;
        $$.value = 0.0; }
  ;

hierarchical_identifier
  : IDENTIFIER
      { $$ = $1; }
  | hierarchical_identifier HCHAR IDENTIFIER
      { int len = strlen($1) + strlen($3) + 2;
	char*tmp = realloc($1, len);
	strcat(tmp, ".");
	strcat(tmp, $3);
	free($3);
	$$ = tmp;
      }
  ;

rtriple
  : signed_real_number_opt ':' signed_real_number_opt ':' signed_real_number_opt
      { switch(sdf_min_typ_max) {
	    case _vpiDelaySelMinimum:
	       $$ = $1;
	       break;
	    case _vpiDelaySelTypical:
	       $$ = $3;
	       break;
	    case _vpiDelaySelMaximum:
	       $$ = $5;
	       break;
	}
	  /* At least one of the values must be defined. */
	if (! ($1.defined || $3.defined || $5.defined)) {
	      vpi_printf("SDF ERROR: %s:%d: rtriple must have at least one "
	                 "defined value.\n", sdf_parse_path, @1.first_line);
	}
      }
  ;

signed_real_number_opt
  : /* When missing. */
      { $$.value = 0.0;
	$$.defined = 0;
      }
  | signed_real_number
      { $$.value = $1;
	$$.defined = 1;
      }
  ;

signed_real_number
  :     REAL_NUMBER { $$ = $1; }
  | '+' REAL_NUMBER { $$ = $2; }
  | '-' REAL_NUMBER { $$ = -$2; }
  |     INTEGER { $$ = $1; }
  | '+' INTEGER { $$ = $2; }
  | '-' INTEGER { $$ = -(double)$2; }
  ;

%%

void yyerror(struct sdf_parse_progress*progress, const char*msg)
{
      if (!progress->first_error_line)
            progress->first_error_line = yylloc.first_line;
      vpi_printf("SDF ERROR: %s:%d: %s\n", sdf_parse_path, yylloc.first_line, msg);
}
