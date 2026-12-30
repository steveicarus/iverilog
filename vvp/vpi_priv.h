#ifndef IVL_vpi_priv_H
#define IVL_vpi_priv_H
/*
 * Copyright (c) 2001-2026 Stephen Williams (steve@icarus.com)
 * Copyright (c) 2016 CERN Michele Castellana (michele.castellana@cern.ch)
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

# include  "sv_vpi_user.h"
# include  "vvp_net.h"
# include  "config.h"

# include  <map>
# include  <set>
# include  <string>
# include  <vector>

/*
 * Added to use some "vvp_fun_modpath_src"
 * and "vvp_fun_modpath" classes definitions
 */
#include  "delay.h"


class class_type;
class vvp_darray;
class vvp_fun_arrayport;

typedef struct __vpiArray* vvp_array_t;

/*
 * This header file contains the internal definitions that the vvp
 * program uses to implement the public interface in the vpi_user.h
 * header file elsewhere.
 */

#if defined(__MINGW32__) || defined (__CYGWIN__)
extern vpip_routines_s vpi_routines;
#endif

/*
 * Routines/definitions used to build the file/line number tracing object.
 */
#define _vpiFileLine    0x1000003
#define _vpiDescription 0x1000004

extern bool show_file_line;
extern bool code_is_instrumented;

extern vpiHandle vpip_build_file_line(const char*description,
                                      long file_idx, long lineno);

/*
 * vpi_type_values returns the text form of the vpi type. If the type name
 * is unknown, then return the number stringified. Note that the return
 * value may return to a static buffer.
 */
extern const char* vpi_type_as_string(PLI_INT32 code);

/*
 * Return the port direction as a string.
 */
extern const char* direction_as_string(int dir);

/*
 * Private VPI properties that are only used in the cleanup code.
 */
#if defined(CHECK_WITH_VALGRIND) && !defined(BR916_STOPGAP_FIX)
#define _vpiFromThr 0x1000001
#   define _vpiNoThr   0
#   define _vpiString  1
#   define _vpiVThr    2
#   define _vpiWord    3
#   define _vpi_at_PV  4
#   define _vpi_at_A   5
#   define _vpi_at_APV 6
#   define _vpi_at_PQ  7
#endif


/*
 * The vpi_mode_flag contains the major mode for VPI use. This is used
 * to generate error messages when vpi functions are called
 * incorrectly.
 */
enum vpi_mode_t {
      VPI_MODE_NONE =0,
	/* The compiler is calling a register function. */
      VPI_MODE_REGISTER,
	/* The compiler is calling a compiletf function. */
      VPI_MODE_COMPILETF,
	/* The compiler is calling a calltf function. */
      VPI_MODE_CALLTF,
	/* We are in the midst of a RWSync callback. */
      VPI_MODE_RWSYNC,
	/* We are in a ROSync callback. */
      VPI_MODE_ROSYNC
};
extern vpi_mode_t vpi_mode_flag;

/*
 * This structure is the very base of a vpiHandle. Every handle
 * structure is derived from this class so that the library can
 * internally pass the derived types as pointers to one of these.
 */
class __vpiHandle {
    public:
      inline __vpiHandle() { }
	// The destructor is virtual so that dynamic types will work.
      virtual ~__vpiHandle();

      virtual int get_type_code(void) const =0;
      virtual int vpi_get(int code);
      virtual int64_t vpi_get64(int code);
      virtual char* vpi_get_str(int code);

      virtual void vpi_get_value(p_vpi_value val);
      virtual vpiHandle vpi_put_value(p_vpi_value val, int flags);
      virtual vpiHandle vpi_handle(int code);
      virtual vpiHandle vpi_iterate(int code);
      virtual vpiHandle vpi_index(int idx);
      virtual void vpi_get_delays(p_vpi_delay del);
      virtual void vpi_put_delays(p_vpi_delay del);

	// Objects may have destroyer functions of their own. If so,
	// then this virtual method will return a POINTER to that
	// function. The pointer is used to "delete" the object, which
	// is why the function itself cannot be a method.
      typedef int (*free_object_fun_t)(vpiHandle);
      virtual free_object_fun_t free_object_fun(void);
};


/*
 * The vpiHandle for an iterator has this structure. The definition of
 * the methods lives in vpi_iter.c
 *
 * The args and nargs members point to the array of vpiHandle objects
 * that are to be iterated over. The next member is the index of the
 * next item to be returned by a vpi_scan.
 *
 * The free_args_flag member is true if when this iterator object is
 * released it must also free the args array.
 */
struct __vpiIterator : public __vpiHandle {
      __vpiIterator();
      int get_type_code(void) const override;
      free_object_fun_t free_object_fun(void) override;

      vpiHandle *args;
      unsigned  nargs;
      unsigned  next;
      bool free_args_flag;
};

extern vpiHandle vpip_make_iterator(unsigned nargs, vpiHandle*args,
				    bool free_args_flag);

class __vpiDecConst : public __vpiHandle {
    public:
      explicit __vpiDecConst(int val =0);
      __vpiDecConst(const __vpiDecConst&that);
# if __cplusplus >= 201103L
      __vpiDecConst& operator = (const __vpiDecConst&that) = default;
# endif
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      void vpi_get_value(p_vpi_value val) override;

    public:
      inline int get_value() const { return value; }
      inline void set_value(int val) { value = val; }

    private:
      int value;
};

/*
 * This represents callback handles. There are some private types that
 * are defined and used in vpi_callback.cc. The __vpiCallback are
 * always used in association with vvp_vpi_callback objects.
 */
struct __vpiCallback : public __vpiHandle {
      __vpiCallback();
      ~__vpiCallback() override;
      int get_type_code(void) const override;

	// Used for listing callbacks.
      struct __vpiCallback*next;

	// user supplied callback data
      struct t_cb_data cb_data;
};

class value_callback : public __vpiCallback {
    public:
      explicit value_callback(p_cb_data data);
	// Return true if the callback really is ready to be called
      virtual bool test_value_callback_ready(void);

    public:
	// user supplied callback data
      struct t_vpi_time cb_time;
      struct t_vpi_value cb_value;
	// The list of the object this callback watches, or nil if it
	// is in no list (the object has no value changes).
      struct __vpiCallback**list;
};

/*
 * Value change callbacks are kept in a list on the object they watch.
 * vpi_remove_cb() unlinks and deletes a callback at once, unless its
 * list is being run: then it only clears cb_rtn, and the loop that runs
 * the list reaps it. The loop holds on to the next entry while it calls
 * a callback, so must make a vpip_callback_list_run while it does.
 */
extern void vpip_add_value_callback(struct __vpiCallback**list, value_callback*cb);

class vpip_callback_list_run {
    public:
      explicit vpip_callback_list_run(struct __vpiCallback**list);
      ~vpip_callback_list_run();

      vpip_callback_list_run(const vpip_callback_list_run&) = delete;
      vpip_callback_list_run& operator=(const vpip_callback_list_run&) = delete;

    private:
      struct __vpiCallback**list_;
};

extern void callback_execute(struct __vpiCallback*cur);
extern value_callback* vpip_make_delay_term_callback(p_cb_data data);

struct __vpiSystemTime : public __vpiHandle {
      __vpiSystemTime();
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      char*vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;
      vpiHandle vpi_handle(int code) override;

      __vpiScope*scope;
};

struct __vpiScopedTime : public __vpiSystemTime {
      __vpiScopedTime();
      char*vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;
};
struct __vpiScopedSTime : public __vpiSystemTime {
      __vpiScopedSTime();
      int vpi_get(int code) override;
      char*vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;
};
struct __vpiScopedRealtime : public __vpiSystemTime {
      __vpiScopedRealtime();
      int vpi_get(int code) override;
      char*vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;
};

/*
 * Scopes are created by .scope statements in the source. These
 * objects hold the items and properties that are knowingly bound to a
 * scope.
 */
class __vpiScope : public __vpiHandle {

    public:
      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      vpiHandle vpi_handle(int code) override;
      vpiHandle vpi_iterate(int code) override;

    public:
	// Return the BASE name of the scope. This does not include
	// any of the parent hierarchy.
      inline const char*scope_name() const { return name_; }

      inline const char*scope_def_name() const { return tname_; }
	// TRUE if this is an automatic func/task/block
      inline bool is_automatic() const { return is_automatic_; }

    public:
      __vpiScope *scope;
      unsigned file_idx;
      unsigned lineno;
      unsigned def_file_idx;
      unsigned def_lineno;
      bool is_cell;
	/* The scope has a system time of its own. */
      __vpiScopedTime scoped_time;
      struct __vpiScopedSTime scoped_stime;
      struct __vpiScopedRealtime scoped_realtime;
	/* Keep an array of internal scope items. */
      std::vector<class __vpiHandle*> intern;
	/* Set of types */
      std::map<std::string,class_type*> classes;
        /* Keep an array of items to be automatically allocated */
      struct automatic_hooks_s**item;
      unsigned nitem;
        /* Keep a list of live contexts. */
      vvp_context_t live_contexts;
        /* Keep a list of freed contexts. */
      vvp_context_t free_contexts;
	/* Keep a list of threads in the scope. */
      std::set<vthread_t> threads;
      signed int time_units :8;
      signed int time_precision :8;

    protected:
      __vpiScope(const char*nam, const char*tnam, bool is_auto_flag =false);

    private:
	/* The scope has a name. */
      const char*name_;
      const char*tname_;
	/* the scope may be "automatic" */
      bool is_automatic_;
};

class vpiScopeFunction  : public __vpiScope {
    public:
      inline vpiScopeFunction(const char*nam, const char*tnam,
			      bool auto_flag, int func_type, unsigned func_wid, vvp_bit4_t func_init_val)
      : __vpiScope(nam,tnam, auto_flag), func_ret_val(0), func_type_(func_type),
        func_wid_(func_wid), func_init_val_(func_init_val)

      { }

      int get_type_code(void) const override { return vpiFunction; }
      int vpi_get(int code) override
      {
	    switch (code) {
		case vpiFuncType:
		  return func_type_;
		default:
		  return __vpiScope::vpi_get(code);
	    }
      }

    public:
      inline unsigned get_func_width(void) const { return func_wid_; }
      inline vvp_bit4_t get_func_init_val(void) const { return func_init_val_; }
      vvp_net_t*func_ret_val;

    private:
      int func_type_;
      unsigned func_wid_;
      vvp_bit4_t func_init_val_;
};

extern __vpiScope* vpip_peek_current_scope(void);
extern void vpip_attach_to_scope(__vpiScope*scope, vpiHandle obj);
extern void vpip_attach_to_current_scope(vpiHandle obj);
extern __vpiScope* vpip_peek_context_scope(void);
extern unsigned vpip_add_item_to_context(automatic_hooks_s*item,
                                         __vpiScope*scope);
extern vpiHandle vpip_make_root_iterator(int type_code);
extern void vpip_make_root_iterator(class __vpiHandle**&table,
				    unsigned&ntable);

/*
 * Signals include the variable types (reg, integer, time) and are
 * distinguished by the vpiType code. They also have a parent scope,
 * a declared name and declaration indices.
 */
struct __vpiSignal : public __vpiHandle {
      int vpi_get(int code) override;
      int64_t vpi_get64(int code) override;
      char* vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;
      vpiHandle vpi_put_value(p_vpi_value val, int flags) override;
      vpiHandle vpi_handle(int code) override;
      vpiHandle vpi_iterate(int code) override;
      vpiHandle vpi_index(int idx) override;

    public:
      unsigned width() const;
      vpiHandle get_index(int index);
      void get_bit_value(const struct __vpiBit*bit, p_vpi_value vp);
      vpiHandle put_bit_value(struct __vpiBit*bit, p_vpi_value vp, int flags);
      void make_bits();

      struct __vpiBit*bits;
      vpiHandle enum_typespec; // Owned by its declaring scope.

    public:
      union { // The scope or parent array that contains me.
	    vpiHandle parent;
	    __vpiScope* scope;
      } within;
      union { // The name of this reg/net, or the index for array words.
            const char*name;
            vpiHandle index;
      } id;
	/* The indices that define the width and access offset. */
      __vpiDecConst msb, lsb;
	/* Flags */
      unsigned signed_flag  : 1;
      unsigned is_netarray  : 1; // This is word of a net array
      unsigned vec_flag     : 1; // A vector (has a range), not a scalar
      unsigned two_state    : 1; // This is a 2-state net
	/* The represented value is here. */
      vvp_net_t*node;

    public:
      static void*operator new(std::size_t size);
      static void operator delete(void*); // not implemented
    protected:
      inline __vpiSignal() : bits(NULL), enum_typespec(NULL) { }
    private: // Not implemented
      static void*operator new[] (std::size_t size);
      static void operator delete[](void*);
};
extern unsigned vpip_size(const __vpiSignal *sig);
extern __vpiScope* vpip_scope(__vpiSignal*sig);

extern vpiHandle vpip_make_int2(const char*name, int msb, int lsb,
			       bool signed_flag, vvp_net_t*vec);
extern vpiHandle vpip_make_int4(const char*name, int msb, int lsb,
			       vvp_net_t*vec);
extern vpiHandle vpip_make_var4(const char*name, int msb, int lsb,
			       bool signed_flag, vvp_net_t*net);
extern vpiHandle vpip_make_net4(__vpiScope*scope,
				const char*name, int msb, int lsb,
				bool signed_flag, vvp_net_t*node);

/*
 * This is used to represent a bit in a net/reg.
 */
struct __vpiBit {
      struct as_bit_t : public __vpiHandle {
	    int get_type_code(void) const;
	    int vpi_get(int code);
	    char* vpi_get_str(int code);
	    void vpi_get_value(p_vpi_value val);
	    vpiHandle vpi_put_value(p_vpi_value val, int flags);
	    vpiHandle vpi_handle(int code);
      } as_bit;

      vpiHandle index;

      union {
	    struct __vpiSignal*parent;
	    struct __vpiBit*bit0;
      };

      inline unsigned get_norm_index() const { return this - bit0; }
      inline struct __vpiSignal*get_parent() const {return (bit0 - 1)->parent; }
      int get_index(void) const;
};

class vpiPortBitInfo;

class vpiPortInfo  : public __vpiHandle {
    public:
      vpiPortInfo( __vpiScope *parent,
                    unsigned index,
                    int vpi_direction,
                    unsigned width,
                    const char *name,
                    char* buffer, bool ascending, int right );
      ~vpiPortInfo() override;

      int get_type_code(void) const override { return vpiPort; }
      int get_direction(void) { return direction_; }
      unsigned get_index(void) { return index_; }
      int get_width(void) { return width_; }
      void add_port_bit(vpiPortBitInfo* port_bit) { port_bits_.push_back(port_bit); }

      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      vpiHandle vpi_handle(int code) override;
      vvp_net_t* get_port(void) const { return ref_; }
      vpiHandle vpi_iterate(int code) override;

      vpiHandle vpi_index(int idx) override;
      std::vector<vpiPortBitInfo*> port_bits_;

    private:
      __vpiScope *parent_;
      unsigned  index_;
      int       direction_;
      unsigned  width_;
      bool ascending_;
      int right_;
      const char *name_;
      vvp_net_t *ref_;
};

class vpiPortBitInfo  : public __vpiHandle {
    public:
      vpiPortBitInfo(vpiPortInfo *parent,
                     unsigned bit);
      ~vpiPortBitInfo() override;

      int get_type_code(void) const override { return vpiPortBit; }
      unsigned get_bit(void) const { return bit_; }

      int vpi_get(int code) override;
      vpiHandle vpi_handle(int code) override;

    private:
      vpiPortInfo *parent_;
      unsigned bit_;
};

/*
 * This is used by system calls to represent a bit/part select of
 * a simple variable or constant array word.
 */
struct __vpiPV : public __vpiHandle {
      __vpiPV();
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;
      vpiHandle vpi_put_value(p_vpi_value val, int flags) override;
      vpiHandle vpi_handle(int code) override;

      vpiHandle parent;
      vvp_net_t*net;
      vpiHandle sbase;
      int tbase;
      unsigned width;
	// Convert the bits to 2-state when the value is read.
      bool two_state;
};
extern vpiHandle vpip_make_PV(char*name, int base, int width);
extern vpiHandle vpip_make_PV(char*name, char*symbol, int width);
extern vpiHandle vpip_make_PV(char*name, vpiHandle handle, int width);

struct __vpiModPathTerm : public __vpiHandle {
      __vpiModPathTerm();
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      vpiHandle vpi_handle(int code) override;

      vpiHandle expr;
	/* The value returned by vpi_get(vpiEdge, ...); */
      int edge;
};

struct __vpiModPathSrc : public __vpiHandle {
      __vpiModPathSrc();
      bool ifnone = false;
      std::string sdf_condition;
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;
      vpiHandle vpi_put_value(p_vpi_value val, int flags) override;
      vpiHandle vpi_handle(int code) override;
      vpiHandle vpi_iterate(int code) override;
      vpiHandle vpi_index(int idx) override;
      void vpi_get_delays(p_vpi_delay del) override;
      void vpi_put_delays(p_vpi_delay del) override;
      free_object_fun_t free_object_fun(void) override;

      struct __vpiModPath *dest;
      int   type;

	/* This is the input expression for this modpath. */
      struct __vpiModPathTerm path_term_in;

	/* This is the input net for the modpath. signals on this net
	   are used to determine the modpath. They are *not* propagated
	   anywhere. */
      vvp_net_t *net;
} ;


/*
 *
 * The vpiModPath vpiHandle will define
 * a vpiModPath of record .modpath as defined
 * in the IEEE 1364
 *
 */

struct __vpiModPath {
      __vpiScope   *scope ;

      class vvp_fun_modpath*modpath;

      struct __vpiModPathTerm path_term_out;
      vvp_net_t *input_net  ;
      class modpath_delay_device* delay_device = nullptr;
};


/*
 * The Function is used to create the vpiHandle
 * for vpiModPath && vpiModPathIn objects
 */

extern struct __vpiModPathSrc* vpip_make_modpath_src(struct __vpiModPath*path,
                                                     vvp_net_t *net) ;

extern struct __vpiModPath* vpip_make_modpath(vvp_net_t *net) ;

/*
 *
 * The vpiInterModPath vpiHandle will define
 * a vpiInterModPath of record .intermodpath as defined
 * in the IEEE 1364
 *
 */

struct __vpiInterModPath : public __vpiHandle {
      __vpiInterModPath();
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      void vpi_get_value(p_vpi_value val) override;
      vpiHandle vpi_put_value(p_vpi_value val, int flags) override;
      vpiHandle vpi_handle(int code) override;
      vpiHandle vpi_iterate(int code) override;
      void vpi_get_delays(p_vpi_delay del) override;
      void vpi_put_delays(p_vpi_delay del) override;

      __vpiScope   *scope ;

      vvp_net_t *net;

      vpiPortInfo* port1;
      vpiPortInfo* port2;
      bool port1_has_index;
      int port1_bit_index;
      bool port2_has_index;
      int port2_bit_index;
};


/*
 * The Function is used to create the vpiHandle
 * for vpiInterModPath
 */

extern struct __vpiInterModPath* vpip_find_intermodpath(
      vpiPortInfo* port1, const vpiPortInfo* port2,
      bool port1_has_index, int port1_bit_index,
      bool port2_has_index, int port2_bit_index);
extern struct __vpiInterModPath* vpip_make_intermodpath(
      vvp_net_t *net, vpiPortInfo* port1, vpiPortInfo* port2,
      bool port1_has_index, int port1_bit_index,
      bool port2_has_index, int port2_bit_index);
extern vpiHandle vpip_make_intermodpath_iterator(void);
/* Handle a direct packed connection or an indexed connection through one
 * static part select. Report disconnected bit pairs before inserting a delay. */
extern bool vpip_direct_intermodpath(vpiPortInfo*source, vpiPortInfo*receiver,
                                     bool indexed, unsigned from, unsigned to, vpiHandle&result);

/* Unconditional timing checks and their borrowed signal terminals. */
class vvp_fun_tchk_width;
class vvp_fun_tchk_period;
class vvp_fun_tchk_two_event;
class vvp_fun_tchk_recrem;
class vvp_fun_tchk_setuphold;
class __vpiTchkRefTerm : public __vpiHandle {
    public:
      __vpiTchkRefTerm(int edge, vpiHandle expr, vpiHandle condition = nullptr,
                      unsigned condition_mode = 2);
      ~__vpiTchkRefTerm() override;

      __vpiTchkRefTerm(const __vpiTchkRefTerm&) = delete;
      __vpiTchkRefTerm& operator=(const __vpiTchkRefTerm&) = delete;

      int get_type_code(void) const override { return vpiTchkTerm; }
      int vpi_get(int code) override;
      vpiHandle vpi_handle(int code) override;
    private:
      int edge_;
      vpiHandle expr_;
      vpiHandle condition_;
      bool owns_condition_;
};

class __vpiTchkWidth : public __vpiHandle {
    public:
      __vpiTchkWidth(__vpiScope* scope, unsigned file_idx, unsigned lineno,
                     vvp_fun_tchk_width* fun, unsigned condition_form);
      ~__vpiTchkWidth() override;

      __vpiTchkWidth(const __vpiTchkWidth&) = delete;
      __vpiTchkWidth& operator=(const __vpiTchkWidth&) = delete;

      int get_type_code(void) const override { return vpiTchk; }
      int vpi_get(int code) override;
      vpiHandle vpi_handle(int code) override;
      void vpi_get_delays(p_vpi_delay delays) override;
      void vpi_put_delays(p_vpi_delay delays) override;
      vpiHandle reference_;
      vpiHandle notifier_;
      // Borrowed from the declaring scope, like reference_ and notifier_.
      vpiHandle condition_;
      // 0/1 denote case equality, 2 a bare signal, 3 unavailable metadata.
      unsigned condition_form_;
    private:
      __vpiScope* scope_;
      unsigned file_idx_;
      unsigned lineno_;
      vvp_fun_tchk_width* fun_;
      __vpiTchkRefTerm* reference_term_;
      friend class vvp_fun_tchk_width;
};

class __vpiTchkPeriod : public __vpiHandle {
    public:
      __vpiTchkPeriod(__vpiScope* scope, unsigned file_idx, unsigned lineno,
                     vvp_fun_tchk_period* fun, unsigned condition_form);
      ~__vpiTchkPeriod() override;

      __vpiTchkPeriod(const __vpiTchkPeriod&) = delete;
      __vpiTchkPeriod& operator=(const __vpiTchkPeriod&) = delete;

      int get_type_code(void) const override { return vpiTchk; }
      int vpi_get(int code) override;
      vpiHandle vpi_handle(int code) override;
      void vpi_get_delays(p_vpi_delay delays) override;
      void vpi_put_delays(p_vpi_delay delays) override;
      vpiHandle reference_;
      vpiHandle notifier_;
      // Borrowed from the declaring scope, like reference_ and notifier_.
      vpiHandle condition_;
      // 0/1 denote case equality, 2 a bare signal, 3 unavailable metadata.
      unsigned condition_form_;
    private:
      __vpiScope* scope_;
      unsigned file_idx_;
      unsigned lineno_;
      vvp_fun_tchk_period* fun_;
      __vpiTchkRefTerm* reference_term_;
      friend class vvp_fun_tchk_period;
};

class __vpiTchkTwoEvent : public __vpiHandle {
    public:
      __vpiTchkTwoEvent(__vpiScope* scope, unsigned file_idx, unsigned lineno,
                        vvp_fun_tchk_two_event* fun);
      ~__vpiTchkTwoEvent() override;

      __vpiTchkTwoEvent(const __vpiTchkTwoEvent&) = delete;
      __vpiTchkTwoEvent& operator=(const __vpiTchkTwoEvent&) = delete;

      int get_type_code(void) const override { return vpiTchk; }
      int vpi_get(int code) override;
      vpiHandle vpi_handle(int code) override;
      void vpi_get_delays(p_vpi_delay delays) override;
      void vpi_put_delays(p_vpi_delay delays) override;
      vpiHandle reference_;
      vpiHandle data_;
      vpiHandle notifier_;
      vpiHandle reference_condition_;
      vpiHandle data_condition_;
      unsigned reference_condition_mode_;
      unsigned data_condition_mode_;
    private:
      __vpiScope* scope_;
      unsigned file_idx_;
      unsigned lineno_;
      vvp_fun_tchk_two_event* fun_;
      __vpiTchkRefTerm* reference_term_;
      __vpiTchkRefTerm* data_term_;
      friend class vvp_fun_tchk_two_event;
};

class __vpiTchkRecRem : public __vpiHandle {
    public:
      __vpiTchkRecRem(__vpiScope* scope, unsigned file_idx, unsigned lineno,
                         vvp_fun_tchk_recrem* fun);
      ~__vpiTchkRecRem() override;

      __vpiTchkRecRem(const __vpiTchkRecRem&) = delete;
      __vpiTchkRecRem& operator=(const __vpiTchkRecRem&) = delete;

      int get_type_code(void) const override { return vpiTchk; }
      int vpi_get(int code) override;
      vpiHandle vpi_handle(int code) override;
      void vpi_get_delays(p_vpi_delay delays) override;
      void vpi_put_delays(p_vpi_delay delays) override;
      vpiHandle reference_, data_, notifier_;
      vpiHandle reference_condition_, data_condition_;
      unsigned reference_condition_mode_, data_condition_mode_;
      vpiHandle stamp_ = nullptr, enable_ = nullptr;
      bool stamp_constant_ = true, enable_constant_ = true;
    private:
      __vpiScope* scope_;
      unsigned file_idx_, lineno_;
      vvp_fun_tchk_recrem* fun_;
      __vpiTchkRefTerm* reference_term_;
      __vpiTchkRefTerm* data_term_;
      friend class vvp_fun_tchk_recrem;
};

class __vpiTchkSetupHold : public __vpiHandle {
    public:
      __vpiTchkSetupHold(__vpiScope* scope, unsigned file_idx, unsigned lineno,
                         vvp_fun_tchk_setuphold* fun);
      ~__vpiTchkSetupHold() override;

      __vpiTchkSetupHold(const __vpiTchkSetupHold&) = delete;
      __vpiTchkSetupHold& operator=(const __vpiTchkSetupHold&) = delete;

      int get_type_code(void) const override { return vpiTchk; }
      int vpi_get(int code) override;
      vpiHandle vpi_handle(int code) override;
      void vpi_get_delays(p_vpi_delay delays) override;
      void vpi_put_delays(p_vpi_delay delays) override;
      vpiHandle reference_, data_, notifier_;
      vpiHandle data_bit_ = nullptr;
      vpiHandle reference_condition_, data_condition_;
      unsigned reference_condition_mode_, data_condition_mode_;
      vpiHandle stamp_ = nullptr, enable_ = nullptr;
      bool stamp_constant_ = true, enable_constant_ = true;
    private:
      __vpiScope* scope_;
      unsigned file_idx_, lineno_;
      vvp_fun_tchk_setuphold* fun_;
      __vpiTchkRefTerm* reference_term_;
      __vpiTchkRefTerm* data_term_;
      friend class vvp_fun_tchk_setuphold;
};

extern void vpip_tchk_violation(vpiHandle tchk);

/*
 * These methods support the vpi creation of events. The name string
 * passed in will be saved, so the caller must allocate it (or not
 * free it) after it is handed to this function.
 */
class __vpiNamedEvent : public __vpiHandle {

    public:
      __vpiNamedEvent(__vpiScope*scope, const char*name);
      ~__vpiNamedEvent() override;

      __vpiNamedEvent(const __vpiNamedEvent&) = delete;
      __vpiNamedEvent& operator=(const __vpiNamedEvent&) = delete;

      int get_type_code(void) const override;
      __vpiScope*get_scope(void) const { return scope_; }
      const char*get_name(void) const { return name_; }
      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      vpiHandle vpi_put_value(p_vpi_value val, int flags) override;
      vpiHandle vpi_handle(int code) override;

      inline void add_vpi_callback(value_callback*cb)
      { vpip_add_value_callback(&callbacks_, cb); }

      void run_vpi_callbacks(void);

	/* The functor, used for %set operations. */
      vvp_net_t*funct;

    private:
	/* base name of the event object */
      const char*name_;
	/* Parent scope of this object. */
      __vpiScope*scope_;
	/* List of callbacks interested in this event. */
      __vpiCallback*callbacks_;
};

extern vpiHandle vpip_make_named_event(const char*name, vvp_net_t*f);

/*
 * Memory is an array of bits that is accessible in N-bit chunks, with
 * N being the width of a word. The memory word handle just points
 * back to the memory and uses an index to identify its position in
 * the memory.
 */

extern bool is_net_array(vpiHandle obj);

/*
 * These are the various variable types.
 */
struct __vpiRealVar : public __vpiHandle {
      __vpiRealVar();
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;
      vpiHandle vpi_put_value(p_vpi_value val, int flags) override;
      vpiHandle vpi_handle(int code) override;
      vpiHandle vpi_iterate(int code) override;

      union { // The scope or parent array that contains me.
	    vpiHandle parent;
	    __vpiScope* scope;
      } within;
	/* The name of this variable, or the index for array words. */
      union {
            const char*name;
            vpiHandle index;
      } id;
      unsigned is_netarray  : 1; // This is word of a net array
      unsigned is_wire      : 1; // This is a wire, not a variable
      vvp_net_t*net;
};

extern __vpiScope* vpip_scope(__vpiRealVar*sig);
extern vpiHandle vpip_make_real_var(const char*name, vvp_net_t*net);
extern vpiHandle vpip_make_real_net(__vpiScope*scope,
				    const char*name, vvp_net_t*net);

class __vpiBaseVar : public __vpiHandle {

    public:
      __vpiBaseVar(__vpiScope*scope, const char*name, vvp_net_t*net);
#ifdef CHECK_WITH_VALGRIND
      ~__vpiBaseVar() override;
#endif

      inline vvp_net_t* get_net() const { return net_; }
      inline const char* get_name() const { return name_; }

    protected:
      __vpiScope* scope_;
      const char*name_;

    private:
      vvp_net_t*net_;
};

class __vpiStringVar : public __vpiBaseVar {

    public:
      __vpiStringVar(__vpiScope*scope, const char*name, vvp_net_t*net);

      int get_type_code(void) const override;
      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      vpiHandle vpi_handle(int code) override;
      void vpi_get_value(p_vpi_value val) override;
      vpiHandle vpi_put_value(p_vpi_value val, int flags) override;
};

extern vpiHandle vpip_make_string_var(const char*name, vvp_net_t*net);

struct __vpiArrayBase {
      __vpiArrayBase() : vals_words(NULL) {}
      virtual ~__vpiArrayBase() {}

      virtual unsigned get_size(void) const = 0;
      virtual vpiHandle get_left_range() = 0;
      virtual vpiHandle get_right_range() = 0;
      virtual __vpiScope*get_scope() const = 0;

      virtual int get_word_size() const = 0;
      virtual char*get_word_str(struct __vpiArrayWord*word, int code) = 0;
      virtual void get_word_value(struct __vpiArrayWord*word, p_vpi_value vp) = 0;
      virtual void put_word_value(struct __vpiArrayWord*word, p_vpi_value vp,
                                    int flags) = 0;
      virtual vpiHandle get_iter_index(struct __vpiArrayIterator*iter, int idx) = 0;

    // vpi_iterate is already defined by vpiHandle, so to avoid problems with
    // classes inheriting from vpiHandle and vpiArrayBase just share the common
    // code in the following function
      vpiHandle vpi_array_base_iterate(int code);

      virtual void make_vals_words();

      struct __vpiArrayWord*vals_words;
};

/*
* The vpiArray object holds an array of vpi objects that themselves
* represent the words of the array. The vpi_array_t is a pointer to
* a struct __vpiArray.
*
* The details of the implementation depends on what this is an array
* of. The easiest case is if this is an array of nets.
*
* - Array of Nets:
* If this represents an array of nets, then the nets member points to
* an array of vpiHandle objects. Each vpiHandle is a word. This is
* done because typically each word of a net array is simultaneously
* driven and accessed by other means, so there is no advantage to
* compacting the array in any other way.
*
* - Array of vector4 words.
* In this case, the nets pointer is nil, and the vals4 member points
* to a vvl_vector4array_t object that is a compact representation of
* an array of vvp_vector4_t vectors.
*
* - Array of real variables
* The vals member points to a dynamic array objects that has an
* array of double variables. This is very much like the way the
* vector4 array works.
*/
struct __vpiArray : public __vpiArrayBase, public __vpiHandle {
      int get_type_code(void) const override { return vpiMemory; }
      unsigned get_size() const override { return array_count; }
      vpiHandle get_left_range() override { assert(nets == 0); return &msb; }
      vpiHandle get_right_range() override { assert(nets == 0); return &lsb; }
      __vpiScope*get_scope() const override { return scope; }

      int get_word_size() const override;
      char*get_word_str(struct __vpiArrayWord*word, int code) override;
      void get_word_value(struct __vpiArrayWord*word, p_vpi_value vp) override;
      void put_word_value(struct __vpiArrayWord*word, p_vpi_value vp, int flags) override;

      vpiHandle get_iter_index(struct __vpiArrayIterator*iter, int idx) override;

      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      vpiHandle vpi_handle(int code) override;
      inline vpiHandle vpi_iterate(int code) override { return vpi_array_base_iterate(code); }
      vpiHandle vpi_index(int idx) override;

      void set_word(unsigned idx, unsigned off, const vvp_vector4_t&val);
      void set_word(unsigned idx, double val);
      void set_word(unsigned idx, const std::string&val);
      void set_word(unsigned idx, const vvp_object_t&val);

      vvp_vector4_t get_word(unsigned address);
      double get_word_r(unsigned address);
      void get_word_obj(unsigned address, vvp_object_t&val);
      std::string get_word_str(unsigned address);

      void alias_word(unsigned long addr, vpiHandle word, int msb, int lsb);
      void attach_word(unsigned addr, vpiHandle word);
      void word_change(unsigned long addr, bool changed = true);

      const char*name; /* Permanently allocated string */
      __vpiDecConst first_addr;
      __vpiDecConst last_addr;
      __vpiDecConst msb;
      __vpiDecConst lsb;
      unsigned vals_width;
	// If this is a net array, nets lists the handles.
      vpiHandle*nets;
	// If this is a var array, then these are used instead of nets.
      vvp_vector4array_t*vals4;
      vvp_darray        *vals;

      vvp_fun_arrayport*ports_;
      struct __vpiCallback *vpi_callbacks;
      bool signed_flag;
      bool swap_addr;
	// Words of a variable array: 1 for vectors, 0 for scalars, -1 if
	// the .array statement does not say.
      signed char word_vec;

private:
      unsigned array_count;
      __vpiScope*scope;

friend vpiHandle vpip_make_array(const char*label, const char*name,
                                 int first_addr, int last_addr,
                                 bool signed_flag);
friend void compile_array_alias(char*label, char*name, char*src);
};

class __vpiDarrayVar : public __vpiBaseVar, public __vpiArrayBase {
    public:
      __vpiDarrayVar(__vpiScope*scope, const char*name, vvp_net_t*net);

      int get_type_code() const override { return vpiArrayVar; }
      unsigned get_size() const override;
      vpiHandle get_left_range() override;
      vpiHandle get_right_range() override;
      __vpiScope*get_scope() const override { return scope_; }

      int get_word_size() const override;
      char*get_word_str(struct __vpiArrayWord*word, int code) override;
      void get_word_value(struct __vpiArrayWord*word, p_vpi_value vp) override;
      void put_word_value(struct __vpiArrayWord*word, p_vpi_value vp, int flags) override;

      vpiHandle get_iter_index(struct __vpiArrayIterator*iter, int idx) override;
      inline vpiHandle vpi_iterate(int code) override { return vpi_array_base_iterate(code); }

      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      vpiHandle vpi_handle(int code) override;
      vpiHandle vpi_index(int index) override;

      void vpi_get_value(p_vpi_value val) override;

    protected:
      vvp_darray*get_vvp_darray() const;
      __vpiDecConst left_range_, right_range_;
};

extern vpiHandle vpip_make_darray_var(const char*name, vvp_net_t*net);

class __vpiQueueVar : public __vpiDarrayVar {

    public:
      __vpiQueueVar(__vpiScope*scope, const char*name, vvp_net_t*net);

      int vpi_get(int code) override;
};

extern vpiHandle vpip_make_queue_var(const char*name, vvp_net_t*net);

class __vpiPropQueueRef : public __vpiHandle {

    public:
      explicit __vpiPropQueueRef(__vpiScope*scope, unsigned pidx, bool is_queue);

      int get_type_code(void) const override;
      int vpi_get(int code) override;
      char* vpi_get_str(int code) override;
      void vpi_get_value(p_vpi_value val) override;

      vvp_net_t* class_net_;
      unsigned prop_idx_;
      bool is_queue_;

    private:
      __vpiScope* scope_;
};

extern vpiHandle vpip_make_prop_queue_ref(char* class_label,
                                          unsigned prop_idx,
                                          unsigned is_queue_flag);
extern vvp_darray* vpip_vpi_darray_from_handle(vpiHandle ref);

class __vpiCobjectVar : public __vpiBaseVar {

    public:
      __vpiCobjectVar(__vpiScope*scope, const char*name, vvp_net_t*net);

      int get_type_code(void) const override;
      int vpi_get(int code) override;
      void vpi_get_value(p_vpi_value val) override;
};

extern vpiHandle vpip_make_cobject_var(const char*name, vvp_net_t*net);

/*
 * This is a reference to a real, string or vector property of the object
 * that a class variable holds. It is an argument of a system task or
 * function that writes to the property. The object is looked up when the
 * value is accessed, so that only works during the call.
 */
class __vpiPropertyRef : public __vpiHandle {

    public:
	// The type is the text that the .class statement uses for the
	// type of the property.
      __vpiPropertyRef(__vpiScope*scope, unsigned pidx, const char*type);

      int get_type_code(void) const override;
      int vpi_get(int code) override;
      char*vpi_get_str(int code) override;
      vpiHandle vpi_handle(int code) override;
      void vpi_get_value(p_vpi_value val) override;
      vpiHandle vpi_put_value(p_vpi_value val, int flags) override;

      vvp_net_t*class_net_;

    private:
      class vvp_cobject*get_object_() const;

      __vpiScope*scope_;
      unsigned pidx_;
	// This is 'r', 'S', 'b' (2-state vector) or 'L' (4-state vector).
      char kind_;
      bool signed_;
      unsigned width_;
};

extern vpiHandle vpip_make_property_ref(char*class_label, unsigned prop_idx,
					char*type);

/*
 * When a loaded VPI module announces a system task/function, one
 * __vpiUserSystf object is created to hold the definition of that
 * task/function. The distinction between task and function is stored
 * in the vpi_systf_data structure data that was supplied by the
 * external module.
 *
 * When the compiler encounters a %vpi_call statement, it creates a
 * __vpiSysTaskCall to represent that particular call. The call refers
 * to the definition handle so that when the %vpi_call instruction is
 * encountered at run-time, the definition can be located and used.
 *
 * The vpiSysTaskCall handles both functions and tasks, as the two are
 * extremely similar. The different VPI type is reflected in a
 * different vpi_type pointer in the base structure. The only
 * additional part is the vbit/vwid that is used by the put of the
 * system function call to place the values in the vthread bit space.
 */
struct __vpiUserSystf : public __vpiHandle {
      __vpiUserSystf();
      int get_type_code(void) const override;

      s_vpi_systf_data info;
      bool is_user_defn;
};

extern vpiHandle vpip_make_systf_iterator(void);

extern struct __vpiUserSystf* vpip_find_systf(const char*name);


struct __vpiSysTaskCall : public __vpiHandle {

      __vpiScope* scope;
      struct __vpiUserSystf*defn;
      unsigned nargs;
      vpiHandle*args;
	/* Stack consumed by this call */
      unsigned vec4_stack;
      unsigned real_stack;
      unsigned string_stack;
	/* Support for vpi_get_userdata. */
      void*userdata;
	// This is set if this is a structural call to a function
      class    vvp_net_t*fnet;
      unsigned file_idx;
      unsigned lineno;
      bool put_value;
    protected:
      inline __vpiSysTaskCall()
      {
	    vec4_stack = 0;
	    real_stack = 0;
	    string_stack = 0;
      }
};

extern struct __vpiSysTaskCall*vpip_cur_task;

/*
 * The persistent flag to vpip_make_string_const causes the created
 * handle to be persistent. This is necessary for cases where the
 * string handle may be reused, which is the normal case.
 *
 * When constructing with a string, the class takes possession of the
 * text value string, and will delete it in the constructor.
 */

vpiHandle vpip_make_string_const(char*text, bool persistent =true);
vpiHandle vpip_make_string_param(const char*name, char*value, bool local_flag,
                                 long file_idx, long lineno);

struct __vpiBinaryConst : public __vpiHandle {
      __vpiBinaryConst();
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      void vpi_get_value(p_vpi_value val) override;

      vvp_vector4_t bits;
	/* TRUE if this constant is signed. */
      unsigned signed_flag :1;
	/* TRUE if this constant has an explicit size (i.e. 19'h0 vs. 'h0) */
      unsigned sized_flag  :1;
};

vpiHandle vpip_make_binary_const(unsigned wid, const char*bits);
vpiHandle vpip_make_binary_const(unsigned wid, vvp_bit4_t val);
vpiHandle vpip_make_binary_param(const char*name, const vvp_vector4_t&bits,
				 bool signed_flag, bool local_flag,
				 long file_idx, long lineno);

class __vpiRealConst : public __vpiHandle {
    public:
      explicit __vpiRealConst(double);
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      void vpi_get_value(p_vpi_value val) override;

      double value;
};

vpiHandle vpip_make_real_const(double value);
vpiHandle vpip_make_real_param(const char*name, double value, bool local_flag,
                               long file_idx, long lineno);

class __vpiNullConst : public __vpiHandle {
    public:
      explicit __vpiNullConst();
      int get_type_code(void) const override;
      int vpi_get(int code) override;
      void vpi_get_value(p_vpi_value val) override;
};

vpiHandle vpip_make_null_const();

/*
 *  This one looks like a constant, but really is a vector in the current
 *  thread.
 */

vpiHandle vpip_make_vthr_word(unsigned base, const char*type);
vpiHandle vpip_make_vthr_str_stack(unsigned depth);
vpiHandle vpip_make_vthr_vec4_stack(unsigned depth, bool signed_flag, unsigned wid);

vpiHandle vpip_make_vthr_A(char*label, unsigned index);
vpiHandle vpip_make_vthr_A(char*label, char*symbol);
vpiHandle vpip_make_vthr_A(char*label, vpiHandle handle);
vpiHandle vpip_make_vthr_APV(char*label, unsigned index, unsigned bit, unsigned wid);

/*
 * Make a part select of a signal or array word read as a 2-state value.
 * This is for a 2-state member of a 4-state packed structure.
 */
vpiHandle vpip_make_two_state(vpiHandle ref);
extern bool vpip_set_APV_two_state(vpiHandle ref);

/*
 * This function is called before any compilation to load VPI
 * modules. This gives the modules a chance to announce their
 * contained functions before compilation commences. It is called only
 * once per module.
 */
extern "C" void vpip_load_module(const char*name);

extern "C" void vpip_clear_module_paths();
extern "C" void vpip_add_module_path(const char *path);
extern "C" void vpip_add_env_and_default_module_paths();

/*
 * The vpip_build_vpi_call function creates a __vpiSysTaskCall object
 * and returns the handle. The compiler uses this function when it
 * encounters a %vpi_call or %vpi_func statement.
 *
 * The %vpi_call instruction has as its only parameter the handle that
 * is returned by the vpip_build_vpi_call. This includes all the
 * information needed by vpip_execute_vpi_call to actually execute the
 * call. However, the vpiSysTaskCall that is the returned handle,
 * holds a parameter argument list that is passed in here.
 *
 * The val_type and return_width fields are used if this turns out to
 * be a system function. In that case, the val_type encodes the return
 * type (-vpiRealVal, -vpiVectorVal) and if a vector the return_width
 * has the vector width.
 *
 * Note that the argv array is saved in the handle, and should should
 * not be released by the caller.
 */
extern vpiHandle vpip_build_vpi_call(const char*name,
				     int val_type, unsigned return_width,
				     class vvp_net_t*fnet,
				     bool func_as_task_err,
				     bool func_as_task_warn,
				     unsigned argc,
				     vpiHandle*argv,
				     unsigned vec4_stack,
				     unsigned real_stack,
				     unsigned string_stack,
				     long file_idx,
				     long lineno);

extern vthread_t vpip_current_vthread;

extern void vpip_execute_vpi_call(vthread_t thr, vpiHandle obj);


/*
 * These are functions used by the compiler to prepare for compilation
 * and to finish compilation in preparation for execution.
 */

vpiHandle vpip_sim_time(__vpiScope*scope, bool is_stime);
vpiHandle vpip_sim_realtime(__vpiScope*scope);

extern int vpip_get_time_precision(void);
extern void vpip_set_time_precision(int pres);

extern __vpiScope*vpip_timescale_scope_from_handle(vpiHandle obj);

extern int vpip_time_units_from_handle(vpiHandle obj);
extern int vpip_time_precision_from_handle(vpiHandle obj);

extern double vpip_scaled_time_from_handle(vvp_time64_t time, vpiHandle obj);

extern void vpip_time_to_timestruct(struct t_vpi_time*ts, vvp_time64_t ti);
extern vvp_time64_t vpip_timestruct_to_time(const struct t_vpi_time*ts);

extern double vpip_time_to_scaled_real(vvp_time64_t ti, const __vpiScope*sc);
extern vvp_time64_t vpip_scaled_real_to_time64(double val, const __vpiScope*sc);

/*
 * These functions are used mostly as compile time to strings into
 * permallocated memory. The vpip_string function is the most general,
 * it allocates a fresh string no matter what. The vpip_name_string
 * allocates a string and keeps a pointer in the hash, and tries to
 * reuse it if it can. This us useful for handle names, which may be
 * reused in different scopes.
 */
extern const char* vpip_string(const char*str);
extern const char* vpip_name_string(const char*str);


/*
 * This function is used to make decimal string versions of various
 * vectors. The input format is a vvp_vector4_t, and the result is
 * written into buf, without overflowing nbuf.
 */
extern unsigned vpip_vec4_to_dec_str(const vvp_vector4_t&vec4,
				     char *buf, unsigned int nbuf,
				     int signed_flag);


extern void vpip_vec4_to_hex_str(const vvp_vector4_t&bits, char*buf,
				 unsigned nbuf);

extern void vpip_vec4_to_oct_str(const vvp_vector4_t&bits, char*buf,
				 unsigned nbuf);

extern void vpip_bin_str_to_vec4(vvp_vector4_t&val, const char*buf);
extern void vpip_oct_str_to_vec4(vvp_vector4_t&val, const char*str);
extern void vpip_dec_str_to_vec4(vvp_vector4_t&val, const char*str);
extern void vpip_hex_str_to_vec4(vvp_vector4_t&val, const char*str);

extern vvp_vector4_t vec4_from_vpi_value(s_vpi_value*vp, unsigned wid);
extern double real_from_vpi_value(s_vpi_value*vp);

extern void vpip_vec4_get_value(const vvp_vector4_t&word_val, unsigned width,
				bool signed_flag, s_vpi_value*vp);
extern void vpip_vec2_get_value(const vvp_vector2_t&word_val, unsigned width,
				bool signed_flag, s_vpi_value*vp);
extern void vpip_real_get_value(double real, s_vpi_value*vp);
extern void vpip_string_get_value(const std::string&val, s_vpi_value*vp);

/*
 * Function defined in vpi_signal.cc to manage vpi_get_* persistent
 * storage.
 */
enum vpi_rbuf_t {
      RBUF_VAL =0,
	/* Storage for *_get_value() */
      RBUF_STR,
	/* Storage for *_get_str() */
      RBUF_DEL
	/* Delete the storage for both buffers. */
};
extern void *need_result_buf(unsigned cnt, vpi_rbuf_t type);
/* following two routines use need_result_buf(, RBUF_STR) */
extern char *simple_set_rbuf_str(const char *s1);
extern char *generic_get_str(int code, vpiHandle ref, const char *name, const char *index);

/* A routine to find the enclosing module. */
extern vpiHandle vpip_module(__vpiScope*scope);

extern int vpip_delay_selection;

/* A flag to disable output to MCD bit 0. */
extern bool vpip_mcd0_disable;

inline uint64_t vlg_round_to_u64(double rval)
{
      // Directly casting a negative double to an unsigned integer types is
      // undefined behavior and behaves differently on different architectures.
      // Cast to signed integer first to get the behavior we want.
      return static_cast<uint64_t>(static_cast<int64_t>(std::round(rval)));
}

#endif /* IVL_vpi_priv_H */
