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
# include  "vthread.h"
# include  "codes.h"
# include  "compile.h"
# include  "schedule.h"
# include  "ufunc.h"
# include  "event.h"
# include  "vpi_priv.h"
# include  "vvp_net_sig.h"
# include  "vvp_cobject.h"
# include  "vvp_darray.h"
# include  "class_type.h"
#ifdef CHECK_WITH_VALGRIND
# include  "vvp_cleanup.h"
#endif
# include  <map>
# include  <set>
# include  <map>
# include  <typeinfo>
# include  <memory>
# include  <vector>
# include  <cstdlib>
# include  <climits>
# include  <cstring>
# include  <cmath>
# include  <cassert>

# include  <iostream>
# include  <sstream>
# include  <cstdio>

using namespace std;

/* This is the size of an unsigned long in bits. This is just a
   convenience macro. */
# define CPU_WORD_BITS (8*sizeof(unsigned long))
# define TOP_BIT (1UL << (CPU_WORD_BITS-1))

/*
 * This vthread_s structure describes all there is to know about a
 * thread, including its program counter, all the private bits it
 * holds, and its place in other lists.
 *
 *
 * ** Notes On The Interactions of %fork/%join/%end:
 *
 * The %fork instruction creates a new thread and pushes that into a
 * set of children for the thread. This new thread, then, becomes a
 * child of the current thread, and the current thread a parent of the
 * new thread. Any child can be reaped by a %join.
 *
 * Children that are detached with %join/detach need to have a different
 * parent/child relationship since the parent can still effect them if
 * it uses the %disable/fork or %wait/fork opcodes. The i_am_detached
 * flag and detached_children set are used for this relationship.
 *
 * It is a programming error for a thread that created threads to not
 * %join (or %join/detach) as many as it created before it %ends. The
 * children set will get messed up otherwise.
 *
 * the i_am_joining flag is a clue to children that the parent is
 * blocked in a %join and may need to be scheduled. The %end
 * instruction will check this flag in the parent to see if it should
 * notify the parent that something is interesting.
 *
 * The i_have_ended flag, on the other hand, is used by threads to
 * tell their parents that they are already dead. A thread that
 * executes %end will set its own i_have_ended flag and let its parent
 * reap it when the parent does the %join. If a thread has its
 * schedule_parent_on_end flag set already when it %ends, then it
 * reaps itself and simply schedules its parent. If a child has its
 * i_have_ended flag set when a thread executes %join, then it is free
 * to reap the child immediately.
 */

struct vthread_s {
      vthread_s();

      void debug_dump(ostream&fd, const char*label_text);

	/* This is the program counter. */
      vvp_code_t pc;
	/* These hold the private thread bits. */
      enum { FLAGS_COUNT = 512, WORDS_COUNT = 16 };
      vvp_bit4_t flags[FLAGS_COUNT];

	/* These are the word registers. */
      union {
	    int64_t  w_int;
	    uint64_t w_uint;
      } words[WORDS_COUNT];

	// These vectors are depths within the parent thread's
	// corresponding stack.  This is how the %ret/* instructions
	// get at parent thread arguments.
      vector<unsigned> args_real;
      vector<unsigned> args_str;
      vector<unsigned> args_vec4;

    private:
      vector<vvp_vector4_t>stack_vec4_;
    public:
      inline vvp_vector4_t pop_vec4(void)
      {
	    assert(! stack_vec4_.empty());
	    vvp_vector4_t val = stack_vec4_.back();
	    stack_vec4_.pop_back();
	    return val;
      }
      inline void push_vec4(const vvp_vector4_t&val)
      {
	    stack_vec4_.push_back(val);
      }
      inline const vvp_vector4_t& peek_vec4(unsigned depth)
      {
	    unsigned size = stack_vec4_.size();
	    assert(depth < size);
	    unsigned use_index = size-1-depth;
	    return stack_vec4_[use_index];
      }
      inline vvp_vector4_t& peek_vec4(void)
      {
	    unsigned use_index = stack_vec4_.size();
	    assert(use_index >= 1);
	    return stack_vec4_[use_index-1];
      }
      inline void poke_vec4(unsigned depth, const vvp_vector4_t&val)
      {
	    assert(depth < stack_vec4_.size());
	    unsigned use_index = stack_vec4_.size()-1-depth;
	    stack_vec4_[use_index] = val;
      }
      inline void pop_vec4(unsigned cnt)
      {
	    while (cnt > 0) {
		  stack_vec4_.pop_back();
		  cnt -= 1;
	    }
      }


    private:
      vector<double> stack_real_;
    public:
      inline double pop_real(void)
      {
	    assert(! stack_real_.empty());
	    double val = stack_real_.back();
	    stack_real_.pop_back();
	    return val;
      }
      inline void push_real(double val)
      {
	    stack_real_.push_back(val);
      }
      inline double peek_real(unsigned depth)
      {
	    assert(depth < stack_real_.size());
	    unsigned use_index = stack_real_.size()-1-depth;
	    return stack_real_[use_index];
      }
      inline void poke_real(unsigned depth, double val)
      {
	    assert(depth < stack_real_.size());
	    unsigned use_index = stack_real_.size()-1-depth;
	    stack_real_[use_index] = val;
      }
      inline void pop_real(unsigned cnt)
      {
	    while (cnt > 0) {
		  stack_real_.pop_back();
		  cnt -= 1;
	    }
      }

	/* Strings are operated on using a forth-like operator
	   set. Items at the top of the stack (back()) are the objects
	   operated on except for special cases. New objects are
	   pushed onto the top (back()) and pulled from the top
	   (back()) only. */
    private:
      vector<string> stack_str_;
    public:
      inline string pop_str(void)
      {
	    assert(! stack_str_.empty());
	    string val = stack_str_.back();
	    stack_str_.pop_back();
	    return val;
      }
      inline void push_str(const string&val)
      {
	    stack_str_.push_back(val);
      }
      inline string&peek_str(unsigned depth)
      {
	    assert(depth<stack_str_.size());
	    unsigned use_index = stack_str_.size()-1-depth;
	    return stack_str_[use_index];
      }
      inline void poke_str(unsigned depth, const string&val)
      {
	    assert(depth < stack_str_.size());
	    unsigned use_index = stack_str_.size()-1-depth;
	    stack_str_[use_index] = val;
      }
      inline void pop_str(unsigned cnt)
      {
	    while (cnt > 0) {
		  stack_str_.pop_back();
		  cnt -= 1;
	    }
      }

	/* Objects are also operated on in a stack. */
    private:
      vector<vvp_object_t> stack_obj_;
    public:
      inline vvp_object_t& peek_object(unsigned depth = 0)
      {
	    assert(stack_obj_.size() > depth);
	    return stack_obj_[stack_obj_.size()-1-depth];
      }
      inline void pop_object(vvp_object_t&obj)
      {
	    obj = peek_object();
	    stack_obj_.pop_back();
      }
      inline void pop_object(unsigned cnt, unsigned skip = 0)
      {
	    assert(cnt+skip <= stack_obj_.size());
	    auto end = stack_obj_.end()-skip;
	    stack_obj_.erase(end-cnt, end);
      }
      inline void push_object(const vvp_object_t&obj)
      {
	    stack_obj_.push_back(obj);
      }
      inline bool object_stack_empty(void) const
      {
	    return stack_obj_.empty();
      }

	/* My parent sets this when it wants me to wake it up. */
      unsigned i_am_joining      :1;
      unsigned i_am_detached     :1;
      unsigned i_am_waiting      :1;
      unsigned i_am_in_function  :1; // True if running function code
      unsigned i_have_ended      :1;
      unsigned i_was_disabled    :1;
      unsigned waiting_for_event :1;
      unsigned is_scheduled      :1;
      unsigned delay_delete      :1;
	/* This points to the children of the thread. */
      set<struct vthread_s*>children;
	/* This points to the detached children of the thread. */
      set<struct vthread_s*>detached_children;
	/* This points to my parent, if I have one. */
      struct vthread_s*parent;
	/* This points to the containing scope. */
      __vpiScope*parent_scope;
      std::shared_ptr<unsigned long> if_report_generation;
      bool flush_if_reports_on_resume = false;
	/* This is used for keeping wait queues. */
      struct vthread_s*wait_next;
	/* These are used to access automatically allocated items. */
      vvp_context_t wt_context, rd_context;
      vector<pair<__vpiScope*, vvp_context_t> > owned_contexts;
	/* A detached child that shares the context of its parent
	   keeps that context alive until the child is deleted. */
      vvp_context_t held_context;
	/* These are used to pass non-blocking event control information. */
      waitable_hooks_s*event;
      uint64_t ecount;
	/* Save the file/line information when available. */
    private:
      char *filenm_;
      unsigned lineno_;
    public:
      void set_fileline(char *filenm, unsigned lineno);
      string get_fileline();

      inline void cleanup()
      {
	    assert(owned_contexts.empty());
	    if (i_was_disabled) {
		  stack_vec4_.clear();
		  stack_real_.clear();
		  stack_str_.clear();
		  stack_obj_.clear();
	    }
	    free(filenm_);
	    filenm_ = 0;
	    assert(stack_vec4_.empty());
	    assert(stack_real_.empty());
	    assert(stack_str_.empty());
	    assert(stack_obj_.empty());
      }
};

inline vthread_s::vthread_s()
{
      filenm_ = 0;
      lineno_ = 0;
}

void vthread_s::set_fileline(char *filenm, unsigned lineno)
{
      assert(filenm);
      if (!filenm_ || (strcmp(filenm_, filenm) != 0)) {
	    free(filenm_);
	    filenm_ = strdup(filenm);
      }
      lineno_ = lineno;
}

inline string vthread_s::get_fileline()
{
      ostringstream buf;
      if (filenm_) {
	    buf << filenm_ << ":" << lineno_ << ": ";
      }
      string res = buf.str();
      return res;
}

void vthread_s::debug_dump(ostream&fd, const char*label)
{
      fd << "**** " << label << endl;
      fd << "**** ThreadId: " << this << ", parent id: " << parent << endl;

      fd << "**** Flags: ";
      for (int idx = 0 ; idx < FLAGS_COUNT ; idx += 1)
	    fd << flags[idx];
      fd << endl;
      fd << "**** vec4 stack..." << endl;
      for (size_t idx = stack_vec4_.size() ; idx > 0 ; idx -= 1)
	    fd << "    " << (stack_vec4_.size()-idx) << ": " << stack_vec4_[idx-1] << endl;
      fd << "**** str stack (" << stack_str_.size() << ")..." << endl;
      fd << "**** obj stack (" << stack_obj_.size() << ")..." << endl;
      fd << "**** args_vec4 array (" << args_vec4.size() << ")..." << endl;
      for (size_t idx = 0 ; idx < args_vec4.size() ; idx += 1)
	    fd << "    " << idx << ": " << args_vec4[idx] << endl;
      fd << "**** file/line (";
      if (filenm_) fd << filenm_;
      else fd << "<no file name>";
      fd << ":" << lineno_ << ")" << endl;
      fd << "**** Done ****" << endl;
}

/*
 * This function converts the text format of the string by interpreting
 * any octal characters (\nnn) to their single byte value. We do this here
 * because the text value in the vvp_code_t is stored as a C string. This
 * converts it to a C++ string that can hold binary values. We only have
 * to handle the octal escapes because the main compiler takes care of all
 * the other string special characters and normalizes the strings to use
 * only this format.
 */
static string filter_string(const char*text)
{
      vector<char> tmp (strlen(text)+1);
      size_t dst = 0;
      for (const char*ptr = text ; *ptr ; ptr += 1) {
	    // Not an escape? Move on.
	    if (*ptr != '\\') {
		  tmp[dst++] = *ptr;
		  continue;
	    }

	    // Now we know that *ptr is pointing to a \ character and we
	    // have an octal sequence coming up. Advance the ptr and start
	    // processing octal digits.
	    ptr += 1;
	    if (*ptr == 0)
		  break;

	    char byte = 0;
	    int cnt = 3;
	    while (*ptr && cnt > 0 && *ptr >= '0' && *ptr <= '7') {
		  byte *= 8;
		  byte += *ptr - '0';
		  cnt -= 1;
		  ptr += 1;
	    }

	    // null-bytes are supposed to be removed when assigning a string
	    // literal to a string.
	    if (byte != '\0')
		  tmp[dst++] = byte;

	    // After the while loop above, the ptr points to the next character,
	    // but the for-loop condition is assuming that ptr points to the last
	    // character, since it has the ptr+=1.
	    ptr -= 1;
      }

      // Put a nul byte at the end of the built up string, but really we are
      // using the known length in the string constructor.
      tmp[dst] = 0;
      string res (&tmp[0], dst);
      return res;
}

static void do_join(vthread_t thr, vthread_t child);

__vpiScope* vthread_scope(struct vthread_s*thr)
{
      return thr->parent_scope;
}

struct vthread_s*running_thread = 0;

string get_fileline()
{
      return running_thread->get_fileline();
}

/*
 * Get the class object on the top of the object stack, for an
 * instruction that uses one of its properties. The object stays on the
 * stack. The object handle may be null. There is no property to use
 * then, so report a fatal run time error, finish the simulation and
 * return 0. The caller must then return false to stop the thread.
 */
static vvp_cobject* peek_cobject(vthread_t thr)
{
      const vvp_object_t&obj = thr->peek_object();
      if (vvp_cobject*cobj = obj.peek<vvp_cobject>())
	    return cobj;

      assert(obj.test_nil());
      cerr << thr->get_fileline()
	   << "FATAL: Property accessed through a null object handle in "
	   << vpi_get_str(vpiFullName, thr->parent_scope) << "." << endl;
      vpip_set_return_value(1);
      schedule_finish(0);
      return 0;
}

void vthread_push(struct vthread_s*thr, double val)
{
      thr->push_real(val);
}

void vthread_push(struct vthread_s*thr, const string&val)
{
      thr->push_str(val);
}

void vthread_push(struct vthread_s*thr, const vvp_object_t&val)
{
      thr->push_object(val);
}

void vthread_push(struct vthread_s*thr, const vvp_vector4_t&val)
{
      thr->push_vec4(val);
}

void vthread_pop_real(struct vthread_s*thr, unsigned depth)
{
      thr->pop_real(depth);
}

void vthread_pop_str(struct vthread_s*thr, unsigned depth)
{
      thr->pop_str(depth);
}

void vthread_pop_vec4(struct vthread_s*thr, unsigned depth)
{
      thr->pop_vec4(depth);
}

double vthread_get_real_stack(struct vthread_s*thr, unsigned depth)
{
      return thr->peek_real(depth);
}

const string&vthread_get_str_stack(struct vthread_s*thr, unsigned depth)
{
      return thr->peek_str(depth);
}

const vvp_vector4_t& vthread_get_vec4_stack(struct vthread_s*thr, unsigned depth)
{
      return thr->peek_vec4(depth);
}

/*
 * Some thread management functions
 */
/*
 * Create a queue object of the given type. A vector queue is told its
 * element width, so that it can return a properly sized value for a
 * read of an empty queue. The real and string queues have no element
 * width, so the width is ignored for them. This keeps the queue
 * creation parameterized by the queue type.
 */
template <class VVP_QUEUE> static VVP_QUEUE*make_queue(unsigned)
{
      return new VVP_QUEUE;
}

template <> vvp_queue_vec4*make_queue<vvp_queue_vec4>(unsigned word_wid)
{
      return new vvp_queue_vec4(word_wid);
}

/*
 * This is a function to get a vvp_queue handle from the variable
 * referenced by "net". If the queue is nil, then allocated it and
 * assign the value to the net. Note that this function is
 * parameterized by the queue type so that we can create the right
 * derived type of queue object.
 */
template <class VVP_QUEUE> static vvp_queue*get_queue_object(vthread_t thr, vvp_net_t*net)
{
      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*> (net->fun);
      assert(obj);

      vvp_queue*queue = obj->get_object().peek<vvp_queue>();
      if (queue == 0) {
	    assert(obj->get_object().test_nil());
	    queue = make_queue<VVP_QUEUE>(obj->size());
	    vvp_object_t val (queue);
	    vvp_net_ptr_t ptr (net, 0);
	    vvp_send_object(ptr, val, thr->wt_context);
      }

      return queue;
}

/*
 * Locator and size/word opcodes use the same VVP net for a queue ($) or a
 * dynamic array ([]). Queues are vvp_queue_vec4; dynamic arrays may be
 * vvp_darray_vec4, vvp_darray_atom<>, etc. (all vvp_darray, but vvp_queue
 * also derives from vvp_darray — test queue vec4 first).
 */
static void get_queue_or_darray_vec4_from_net(vthread_t thr, vvp_net_t* net,
					      vvp_queue_vec4*& qsrc,
					      vvp_darray*& dsrc)
{
      vvp_fun_signal_object* obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);
      vvp_object_t top = obj->get_object();
      qsrc = top.peek<vvp_queue_vec4>();
      if (qsrc) {
	    dsrc = 0;
	    return;
      }
      vvp_darray* dany = top.peek<vvp_darray>();
      if (dany && dynamic_cast<vvp_queue*>(dany) == 0) {
	    dsrc = dany;
	    return;
      }
      if (top.test_nil()) {
	    qsrc = new vvp_queue_vec4(obj->size());
	    vvp_object_t val(qsrc);
	    vvp_net_ptr_t ptr(net, 0);
	    vvp_send_object(ptr, val, thr->wt_context);
	    dsrc = 0;
	    return;
      }
      /* e.g. real/string queue — not vec4 queue or plain darray */
      qsrc = 0;
      dsrc = 0;
}

static void get_queue_or_darray_real_from_net(vthread_t thr, vvp_net_t* net,
					      vvp_queue_real*& qsrc,
					      vvp_darray*& dsrc)
{
      vvp_fun_signal_object* obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);
      vvp_object_t top = obj->get_object();
      qsrc = top.peek<vvp_queue_real>();
      if (qsrc) {
	    dsrc = 0;
	    return;
      }
      vvp_darray* dany = top.peek<vvp_darray>();
      if (dany && dynamic_cast<vvp_queue*>(dany) == 0) {
	    dsrc = dany;
	    return;
      }
      if (top.test_nil()) {
	    qsrc = new vvp_queue_real();
	    vvp_object_t val(qsrc);
	    vvp_net_ptr_t ptr(net, 0);
	    vvp_send_object(ptr, val, thr->wt_context);
	    dsrc = 0;
	    return;
      }
      /* e.g. real/string queue — not vec4 queue or plain darray */
      qsrc = 0;
      dsrc = 0;
}

static void get_queue_or_darray_real_from_object(vvp_object_t src_obj,
						 vvp_queue_real*& qsrc,
						 vvp_darray*& dsrc)
{
      if (src_obj.test_nil()) {
	    static vvp_queue_real empty_queue;
	    qsrc = &empty_queue;
	    dsrc = 0;
	    return;
      }

      qsrc = src_obj.peek<vvp_queue_real>();
      if (qsrc) {
	    dsrc = 0;
	    return;
      }
      vvp_darray* dany = src_obj.peek<vvp_darray>();
      if (dany && dynamic_cast<vvp_queue*>(dany) == 0) {
	    dsrc = dany;
	    return;
      }
      qsrc = 0;
      dsrc = 0;
}

static vvp_queue_vec4* get_empty_queue_vec4(unsigned word_wid)
{
      static std::map<unsigned, vvp_queue_vec4*> empty_queues;
      vvp_queue_vec4*& empty_queue = empty_queues[word_wid];
      if (!empty_queue) empty_queue = new vvp_queue_vec4(word_wid);
      return empty_queue;
}

static void get_queue_or_darray_vec4_from_object(vvp_object_t src_obj,
						 unsigned word_wid,
						 vvp_queue_vec4*& qsrc,
						 vvp_darray*& dsrc)
{
      if (src_obj.test_nil()) {
	    qsrc = get_empty_queue_vec4(word_wid);
	    dsrc = 0;
	    return;
      }

      qsrc = src_obj.peek<vvp_queue_vec4>();
      if (qsrc) {
	    dsrc = 0;
	    return;
      }
      vvp_darray* dany = src_obj.peek<vvp_darray>();
      if (dany && dynamic_cast<vvp_queue*>(dany) == 0) {
	    dsrc = dany;
	    return;
      }
      qsrc = 0;
      dsrc = 0;
}

/*
 * The following are used to allow a common template to be written for
 * queue real/string/vec4 operations
 */
inline static void pop_value(vthread_t thr, double&value, unsigned)
{
      value = thr->pop_real();
}

inline static void pop_value(vthread_t thr, string&value, unsigned)
{
      value = thr->pop_str();
}

inline static void pop_value(vthread_t thr, vvp_object_t&value, unsigned)
{
      thr->pop_object(value);
}

inline static void pop_value(vthread_t thr, vvp_vector4_t&value, unsigned wid)
{
      value = thr->pop_vec4();
      assert(value.size() == wid);
}

/*
 * The following are used to allow the queue templates to print correctly.
 */
inline static string get_queue_type(double&)
{
      return "queue<real>";
}

inline static string get_queue_type(vvp_object_t&)
{
      return "queue<object>";
}

inline static string get_queue_type(string&)
{
      return "queue<string>";
}

inline static string get_queue_type(const vvp_vector4_t&value)
{
      ostringstream buf;
      buf << "queue<vector[" << value.size() << "]>";
      string res = buf.str();
      return res;
}

inline static void print_queue_value(double value)
{
      cerr << value;
}

inline static void print_queue_value(const vvp_object_t&)
{
      cerr << "The object";
}

inline static void print_queue_value(const string&value)
{
      cerr << "\"" << value << "\"";
}

inline static void print_queue_value(const vvp_vector4_t&value)
{
      cerr << value;
}

/*
 * The following are used to get a darray/queue default value.
 */
inline static void dq_default(double&value, unsigned)
{
      value = 0.0;
}

inline static void dq_default(string&value, unsigned)
{
      value = "";
}

inline static void dq_default(vvp_object_t&value, unsigned)
{
      value = vvp_object_t();
}

inline static void dq_default(vvp_vector4_t&value, unsigned wid)
{
      value = vvp_vector4_t(wid);
}


template <class T> T coerce_to_width(const T&that, unsigned width)
{
      if (that.size() == width)
	    return that;

      assert(that.size() > width);
      T res (width);
      for (unsigned idx = 0 ;  idx < width ;  idx += 1)
	    res.set_bit(idx, that.value(idx));

      return res;
}

/* Explicitly define the vvp_vector4_t version of coerce_to_width(). */
template vvp_vector4_t coerce_to_width(const vvp_vector4_t&that,
                                       unsigned width);


static void multiply_array_imm(unsigned long*res, const unsigned long*val,
			       unsigned words, unsigned long imm)
{
      for (unsigned idx = 0 ; idx < words ; idx += 1)
	    res[idx] = 0;

      for (unsigned mul_idx = 0 ; mul_idx < words ; mul_idx += 1) {
	    unsigned long sum;
	    unsigned long tmp = multiply_with_carry(val[mul_idx], imm, sum);

	    unsigned long carry = 0;
	    res[mul_idx] = add_with_carry(res[mul_idx], tmp, carry);
	    for (unsigned add_idx = mul_idx+1 ; add_idx < words ; add_idx += 1) {
		  res[add_idx] = add_with_carry(res[add_idx], sum, carry);
		  sum = 0;
	    }
      }
}

/*
 * Allocate a context for use by a child thread. By preference, use
 * the last freed context. If none available, create a new one. Add
 * it to the list of live contexts in that scope.
 */
static vvp_context_t vthread_alloc_context(__vpiScope*scope)
{
      assert(scope->is_automatic());

      vvp_context_t context = scope->free_contexts;
      if (context) {
            scope->free_contexts = vvp_get_next_context(context);
            for (unsigned idx = 0 ; idx < scope->nitem ; idx += 1) {
                  scope->item[idx]->reset_instance(context);
            }
      } else {
            context = vvp_allocate_context(scope->nitem);
            for (unsigned idx = 0 ; idx < scope->nitem ; idx += 1) {
                  scope->item[idx]->alloc_instance(context);
            }
      }

      vvp_set_next_context(context, scope->live_contexts);
      scope->live_contexts = context;

      return context;
}

/*
 * Free a context previously allocated to a child thread by pushing it
 * onto the freed context stack. Remove it from the list of live contexts
 * in that scope.
 */
static void vthread_free_context(vvp_context_t context, __vpiScope*scope);

/*
 * A thread created by a fork in an automatic scope shares the context
 * of its parent. If the thread is detached by join_any or join_none,
 * it may outlive the code that allocated the context, so the context
 * is only freed after the last such thread is deleted. This counts
 * the threads that hold each context, and records the scope of a
 * context whose release has been deferred.
 */
struct context_hold_s {
      unsigned count;
      __vpiScope*deferred_scope;
};
static map<vvp_context_t, context_hold_s> context_holds;

static void vthread_hold_context(vthread_t thr, vvp_context_t context)
{
      assert(thr->held_context == 0);
      context_hold_s&hold = context_holds[context];
      hold.count += 1;
      thr->held_context = context;
}

static void vthread_unhold_context(vthread_t thr)
{
      vvp_context_t context = thr->held_context;
      if (context == 0)
	    return;
      thr->held_context = 0;

      map<vvp_context_t, context_hold_s>::iterator cur = context_holds.find(context);
	// The cleanup at the end of a simulation may have already
	// released the context.
      if (cur == context_holds.end())
	    return;
      assert(cur->second.count > 0);
      cur->second.count -= 1;
      if (cur->second.count > 0)
	    return;

      __vpiScope*scope = cur->second.deferred_scope;
      context_holds.erase(cur);
      if (scope)
	    vthread_free_context(context, scope);
}

static void vthread_free_context(vvp_context_t context, __vpiScope*scope)
{
      assert(scope->is_automatic());
      assert(context);

      map<vvp_context_t, context_hold_s>::iterator hold = context_holds.find(context);
      if (hold != context_holds.end()) {
	    assert(hold->second.count > 0);
	    assert(hold->second.deferred_scope == 0);
	    hold->second.deferred_scope = scope;
	    return;
      }

      if (context == scope->live_contexts) {
            scope->live_contexts = vvp_get_next_context(context);
      } else {
            vvp_context_t tmp = scope->live_contexts;
            while (context != vvp_get_next_context(tmp)) {
                  assert(tmp);
                  tmp = vvp_get_next_context(tmp);
            }
            vvp_set_next_context(tmp, vvp_get_next_context(context));
      }

      vvp_set_next_context(context, scope->free_contexts);
      scope->free_contexts = context;
}

static void vthread_release_context(vthread_t thr)
{
      assert(!thr->owned_contexts.empty());
      const auto allocation = thr->owned_contexts.back();
      vvp_context_t context = allocation.second;
      if (thr->wt_context == context)
	    thr->wt_context = vvp_get_stacked_context(context);
      if (thr->rd_context == context)
	    thr->rd_context = vvp_get_stacked_context(context);
      vthread_free_context(context, allocation.first);
      thr->owned_contexts.pop_back();
}

#ifdef CHECK_WITH_VALGRIND
void contexts_delete(class __vpiScope*scope)
{
      // Simulation can finish while an automatic scope is still active.
      while (scope->live_contexts) {
	    context_holds.erase(scope->live_contexts);
	    vthread_free_context(scope->live_contexts, scope);
      }

      vvp_context_t context = scope->free_contexts;

      while (context) {
	    scope->free_contexts = vvp_get_next_context(context);
	    for (unsigned idx = 0; idx < scope->nitem; idx += 1) {
		  scope->item[idx]->free_instance(context);
	    }
	    free(context);
	    context = scope->free_contexts;
      }
      free(scope->item);
}
#endif

/*
 * Create a new thread with the given start address.
 */
vthread_t vthread_new(vvp_code_t pc, __vpiScope*scope)
{
      vthread_t thr = new struct vthread_s;
      thr->pc     = pc;
	//thr->bits4  = vvp_vector4_t(32);
      thr->parent = 0;
      thr->parent_scope = scope;
      if (running_thread && (scope->get_type_code() == vpiTask
			     || scope->get_type_code() == vpiFunction
			     || scope->get_type_code() == vpiNamedBegin)) {
	    if (!running_thread->if_report_generation)
		  running_thread->if_report_generation = std::make_shared<unsigned long>(0);
	    thr->if_report_generation = running_thread->if_report_generation;
      }
      thr->wait_next = 0;
      thr->wt_context = 0;
      thr->rd_context = 0;
      thr->held_context = 0;

      thr->i_am_joining  = 0;
      thr->i_am_detached = 0;
      thr->i_am_waiting  = 0;
      thr->i_am_in_function = 0;
      thr->is_scheduled  = 0;
      thr->i_have_ended  = 0;
      thr->i_was_disabled = 0;
      thr->delay_delete  = 0;
      thr->waiting_for_event = 0;
      thr->event  = 0;
      thr->ecount = 0;

      thr->flags[0] = BIT4_0;
      thr->flags[1] = BIT4_1;
      thr->flags[2] = BIT4_X;
      thr->flags[3] = BIT4_Z;
      for (int idx = 4 ; idx < 8 ; idx += 1)
	    thr->flags[idx] = BIT4_X;

      scope->threads .insert(thr);
      return thr;
}

#ifdef CHECK_WITH_VALGRIND
#if 0
/*
 * These are not currently correct. If you use them you will get
 * double delete messages. There is still a leak related to a
 * waiting event that needs to be investigated.
 */

static void wait_next_delete(vthread_t base)
{
      while (base) {
	    vthread_t tmp = base->wait_next;
	    delete base;
	    base = tmp;
	    if (base->waiting_for_event == 0) break;
      }
}

static void child_delete(vthread_t base)
{
      while (base) {
	    vthread_t tmp = base->child;
	    delete base;
	    base = tmp;
      }
}
#endif

void vthreads_delete(class __vpiScope*scope)
{
      for (std::set<vthread_t>::iterator cur = scope->threads.begin()
		 ; cur != scope->threads.end() ; ++ cur ) {
	    delete *cur;
      }
      scope->threads.clear();
}
#endif

/*
 * Reaping pulls the thread out of the stack of threads. If I have a
 * child, then hand it over to my parent or fully detach it.
 */
static void vthread_reap(vthread_t thr)
{
      if (! thr->children.empty()) {
	    for (set<vthread_t>::iterator cur = thr->children.begin()
		       ; cur != thr->children.end() ; ++cur) {
		  vthread_t child = *cur;
		  assert(child);
		  assert(child->parent == thr);
		  child->parent = thr->parent;
	    }
      }
      if (! thr->detached_children.empty()) {
	    for (set<vthread_t>::iterator cur = thr->detached_children.begin()
		       ; cur != thr->detached_children.end() ; ++cur) {
		  vthread_t child = *cur;
		  assert(child);
		  assert(child->parent == thr);
		  assert(child->i_am_detached);
		  child->parent = 0;
		  child->i_am_detached = 0;
	    }
      }
      if (thr->parent) {
	      /* assert that the given element was removed. */
	    if (thr->i_am_detached) {
		  size_t res = thr->parent->detached_children.erase(thr);
		  assert(res == 1);
	    } else {
		  size_t res = thr->parent->children.erase(thr);
		  assert(res == 1);
	    }
      }

      thr->parent = 0;

	// Remove myself from the containing scope if needed.
      thr->parent_scope->threads.erase(thr);

      thr->pc = codespace_null();

	/* If this thread is not scheduled, then is it safe to delete
	   it now. Otherwise, let the schedule event (which will
	   execute the thread at of_ZOMBIE) delete the object. */
      if ((thr->is_scheduled == 0) && (thr->waiting_for_event == 0)) {
	    assert(thr->children.empty());
	    assert(thr->wait_next == 0);
	    if (thr->delay_delete)
		  schedule_del_thr(thr);
	    else
		  vthread_delete(thr);
      }
}

void vthread_delete(vthread_t thr)
{
      vthread_unhold_context(thr);
      thr->cleanup();
      delete thr;
}

void vthread_mark_scheduled(vthread_t thr)
{
      while (thr != 0) {
	    assert(thr->is_scheduled == 0);
	    thr->is_scheduled = 1;
	    thr = thr->wait_next;
      }
}

void vthread_mark_final(vthread_t thr)
{
      /*
       * The behavior in a final thread is the same as in a function. Any
       * child thread will be executed immediately rather than being
       * scheduled.
       */
      while (thr != 0) {
	    thr->i_am_in_function = 1;
	    thr = thr->wait_next;
      }
}

void vthread_delay_delete()
{
      if (running_thread)
	    running_thread->delay_delete = 1;
}

/*
 * This function runs each thread by fetching an instruction,
 * incrementing the PC, and executing the instruction. The thread may
 * be the head of a list, so each thread is run so far as possible.
 */
void vthread_run(vthread_t thr)
{
      while (thr != 0) {
	    vthread_t tmp = thr->wait_next;
	    thr->wait_next = 0;

	    assert(thr->is_scheduled);
	    thr->is_scheduled = 0;

            running_thread = thr;

	    if (thr->flush_if_reports_on_resume) {
		  if (thr->if_report_generation)
			++*thr->if_report_generation;
		  thr->flush_if_reports_on_resume = false;
	    }

	    for (;;) {
		  vvp_code_t cp = thr->pc;
		  thr->pc += 1;

		    /* Run the opcode implementation. If the execution of
		       the opcode returns false, then the thread is meant to
		       be paused, so break out of the loop. */
		  bool rc = (cp->opcode)(thr, cp);
		  if (rc == false)
			break;
	    }

	    thr = tmp;
      }
      running_thread = 0;
}

/*
 * The CHUNK_LINK instruction is a special next pointer for linking
 * chunks of code space. It's like a simplified %jmp.
 */
bool of_CHUNK_LINK(vthread_t thr, vvp_code_t code)
{
      assert(code->cptr);
      thr->pc = code->cptr;
      return true;
}

/*
 * This is called by an event functor to wake up all the threads on
 * its list. I in fact created that list in the %wait instruction, and
 * I also am certain that the waiting_for_event flag is set.
 */
void vthread_schedule_list(vthread_t thr)
{
      for (vthread_t cur = thr ;  cur ;  cur = cur->wait_next) {
	    assert(cur->waiting_for_event);
	    cur->waiting_for_event = 0;
	    cur->flush_if_reports_on_resume = true;
      }

      schedule_vthread(thr, 0);
}

vvp_context_t vthread_get_wt_context()
{
      if (running_thread)
            return running_thread->wt_context;
      else
            return 0;
}

vvp_context_t vthread_get_rd_context()
{
      if (running_thread)
            return running_thread->rd_context;
      else
            return 0;
}

vvp_context_item_t vthread_get_wt_context_item(unsigned context_idx)
{
      assert(running_thread && running_thread->wt_context);
      return vvp_get_context_item(running_thread->wt_context, context_idx);
}

vvp_context_item_t vthread_get_rd_context_item(unsigned context_idx)
{
      assert(running_thread && running_thread->rd_context);
      return vvp_get_context_item(running_thread->rd_context, context_idx);
}

vvp_context_t vthread_swap_rd_context(vvp_context_t ctx)
{
      assert(running_thread);
      vvp_context_t old = running_thread->rd_context;
      running_thread->rd_context = ctx;
      return old;
}

/*
 * %abs/wr
 */
bool of_ABS_WR(vthread_t thr, vvp_code_t)
{
      thr->push_real( fabs(thr->pop_real()) );
      return true;
}

bool of_ALLOC(vthread_t thr, vvp_code_t cp)
{
        /* Allocate a context. */
      vvp_context_t child_context = vthread_alloc_context(cp->scope);
      thr->owned_contexts.emplace_back(cp->scope, child_context);

        /* Push the allocated context onto the write context stack. */
      vvp_set_stacked_context(child_context, thr->wt_context);
      thr->wt_context = child_context;

      return true;
}

/*
 * %alloc/fork <scope-label>
 * Allocate the storage of a fork block with automatic variables that is
 * entered from a static scope. The fork block runs in this thread, so
 * the storage is pushed onto both the write and the read context stacks,
 * and the processes of the fork inherit it.
 */
bool of_ALLOC_FORK(vthread_t thr, vvp_code_t cp)
{
      assert(thr->wt_context == thr->rd_context);
      of_ALLOC(thr, cp);
      thr->rd_context = thr->wt_context;
      return true;
}

bool of_AND(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valb = thr->pop_vec4();
      vvp_vector4_t&vala = thr->peek_vec4();
      assert(vala.size() == valb.size());
      vala &= valb;
      return true;
}

/*
 * This function must ALWAYS be called with the val set to the right
 * size, and initialized with BIT4_0 bits. Certain optimizations rely
 * on that.
 */
static void get_immediate_rval(vvp_code_t cp, vvp_vector4_t&val)
{
      uint32_t vala = cp->bit_idx[0];
      uint32_t valb = cp->bit_idx[1];
      unsigned wid  = cp->number;

      if (valb == 0) {
	      // Special case: if the value is zero, we are done
	      // before we start.
	    if (vala == 0) return;

	      // Special case: The value has no X/Z bits, so we can
	      // use the setarray method to write the value all at once.
	    unsigned use_wid = 8*sizeof(unsigned long);
	    if (wid < use_wid)
		  use_wid = wid;
	    unsigned long tmp[1];
	    tmp[0] = vala;
	    val.setarray(0, use_wid, tmp);
	    return;
      }

	// The immediate value can be values bigger then 32 bits, but
	// only if the high bits are zero. So at most we need to run
	// through the loop below 32 times. Maybe less, if the target
	// width is less. We don't have to do anything special on that
	// because vala/valb bits will shift away so (vala|valb) will
	// turn to zero at or before 32 shifts.

      for (unsigned idx = 0 ; idx < wid && (vala|valb) ; idx += 1) {
	    uint32_t ba = 0;
	      // Convert the vala/valb bits to a ba number that
	      // matches the encoding of the vvp_bit4_t enumeration.
	    ba = (valb & 1) << 1;
	    ba |= vala & 1;

	      // Note that the val is already pre-filled with BIT4_0
	      // bits, os we only need to set non-zero bit values.
	    if (ba) val.set_bit(idx, (vvp_bit4_t)ba);

	    vala >>= 1;
	    valb >>= 1;
      }
}

/*
 * %add
 *
 * Pop r,
 * Pop l,
 * Push l+r
 *
 * Pop 2 and push 1 is the same as pop 1 and replace the remaining top
 * of the stack with a new value. That is what we will do.
 */
bool of_ADD(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t r = thr->pop_vec4();
	// Rather then pop l, use it directly from the stack. When we
	// assign to 'l', that will edit the top of the stack, which
	// replaces a pop and a pull.
      vvp_vector4_t&l = thr->peek_vec4();

      l.add(r);

      return true;
}

/*
 * %addi <vala>, <valb>, <wid>
 *
 * Pop1 operand, get the other operand from the arguments, and push
 * the result.
 */
bool of_ADDI(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      vvp_vector4_t&l = thr->peek_vec4();

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t r (wid, BIT4_0);
      get_immediate_rval (cp, r);

      l.add(r);

      return true;
}

/*
 * %add/wr
 */
bool of_ADD_WR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();
      thr->push_real(l + r);
      return true;
}

/* %assign/ar <array>, <delay>
 * Generate an assignment event to a real array. Index register 3
 * contains the canonical address of the word in the memory. <delay>
 * is the delay in simulation time. <bit> is the index register
 * containing the real value.
 */
bool of_ASSIGN_AR(vthread_t thr, vvp_code_t cp)
{
      long adr = thr->words[3].w_int;
      unsigned delay = cp->bit_idx[0];
      double value = thr->pop_real();

      if (adr >= 0) {
	    schedule_assign_array_word(cp->array, adr, value, delay);
      }

      return true;
}

/* %assign/ar/d <array>, <delay_idx>
 * Generate an assignment event to a real array. Index register 3
 * contains the canonical address of the word in the memory.
 * <delay_idx> is the integer register that contains the delay value.
 */
bool of_ASSIGN_ARD(vthread_t thr, vvp_code_t cp)
{
      long adr = thr->words[3].w_int;
      double value = thr->pop_real();

      if (adr >= 0) {
	    vvp_time64_t delay = thr->words[cp->bit_idx[0]].w_uint;
	    schedule_assign_array_word(cp->array, adr, value, delay);
      }

      return true;
}

/* %assign/ar/e <array>
 * Generate an assignment event to a real array. Index register 3
 * contains the canonical address of the word in the memory. <bit>
 * is the index register containing the real value. The event
 * information is contained in the thread event control registers
 * and is set with %evctl.
 */
bool of_ASSIGN_ARE(vthread_t thr, vvp_code_t cp)
{
      long adr = thr->words[3].w_int;
      double value = thr->pop_real();

      if (adr >= 0) {
	    if (thr->ecount == 0) {
		  schedule_assign_array_word(cp->array, adr, value, 0);
	    } else {
		  schedule_evctl(cp->array, adr, value, thr->event,
		                 thr->ecount);
	    }
      }

      return true;
}

/*
 * %assign/obj <var-label>, <delay>
 * %assign/obj/d <var-label>, <delayx>
 * %assign/obj/e <var-label>
 *
 * Pop an object (class handle) from the object stack and schedule a
 * non-blocking assignment of it to the variable.
 */
bool of_ASSIGN_OBJ(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);
      unsigned delay = cp->bit_idx[0];

      vvp_object_t val;
      thr->pop_object(val);

      schedule_assign_object(ptr, val, delay);
      return true;
}

bool of_ASSIGN_OBJD(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);
      vvp_time64_t delay = thr->words[cp->bit_idx[0]].w_uint;

      vvp_object_t val;
      thr->pop_object(val);

      schedule_assign_object(ptr, val, delay);
      return true;
}

bool of_ASSIGN_OBJE(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);

      vvp_object_t val;
      thr->pop_object(val);

      assert(thr->event != 0);
	// If the count is zero then there is no event to wait for.
      if (thr->ecount == 0) {
	    schedule_assign_object(ptr, val, 0);
      } else {
	    schedule_evctl(ptr, val, thr->event, thr->ecount);
      }

      thr->event = 0;
      thr->ecount = 0;

      return true;
}

/*
 * %assign/vec4 <var>, <delay>
 */
bool of_ASSIGN_VEC4(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);
      unsigned delay = cp->bit_idx[0];
      const vvp_vector4_t&val = thr->peek_vec4();

      schedule_assign_vector(ptr, 0, 0, val, delay);
      thr->pop_vec4(1);
      return true;
}

/*
 * Resizes a vector value for a partial assignment so that the value is fully
 * in-bounds of the target signal. Both `val` and `off` will be updated if
 * necessary.
 *
 * Returns false if the value is fully out-of-bounds and the assignment should
 * be skipped. Otherwise returns true.
 */
static bool resize_rval_vec(vvp_vector4_t &val, int64_t &off,
			    unsigned int sig_wid)
{
      unsigned int wid = val.size();

        // Fully in bounds, most likely case
      if (off >= 0 && (uint64_t)off + wid <= sig_wid)
	    return true;

      unsigned int base = 0;
      if (off >= 0) {
	      // Fully out-of-bounds
	    if ((uint64_t)off >= sig_wid)
		  return false;
      } else {
	      // Fully out-of-bounds */
	    if ((uint64_t)(-off) >= wid)
		  return false;

	      // If the index is below the vector, then only assign the high
	      // bits that overlap with the target
	    base = -off;
	    wid += off;
		off = 0;
      }

	// If the value is partly above the target, then only assign
	// the bits that overlap
      if ((uint64_t)off + wid > sig_wid)
	    wid = sig_wid - (uint64_t)off;

      val = val.subvalue(base, wid);

      return true;
}

/*
 * %assign/vec4/a/d <arr>, <offx>, <delx>
 */
bool of_ASSIGN_VEC4_A_D(vthread_t thr, vvp_code_t cp)
{
      int off_idx = cp->bit_idx[0];
      int del_idx = cp->bit_idx[1];
      int adr_idx = 3;

      int64_t  off = off_idx ? thr->words[off_idx].w_int : 0;
      vvp_time64_t del = del_idx? thr->words[del_idx].w_uint : 0;
      long     adr = thr->words[adr_idx].w_int;

      vvp_vector4_t val = thr->pop_vec4();

	// Abort if flags[4] is set. This can happen if the calculation
	// into an index register failed.
      if (thr->flags[4] == BIT4_1)
	    return true;

      if (!resize_rval_vec(val, off, cp->array->get_word_size()))
	    return true;

      schedule_assign_array_word(cp->array, adr, off, val, del);

      return true;
}

/*
 * %assign/vec4/a/e <arr>, <offx>
 */
bool of_ASSIGN_VEC4_A_E(vthread_t thr, vvp_code_t cp)
{
      int off_idx = cp->bit_idx[0];
      int adr_idx = 3;

      int64_t  off = off_idx ? thr->words[off_idx].w_int : 0;
      long     adr = thr->words[adr_idx].w_int;

      vvp_vector4_t val = thr->pop_vec4();

	// Abort if flags[4] is set. This can happen if the calculation
	// into an index register failed.
      if (thr->flags[4] == BIT4_1)
	    return true;

      if (!resize_rval_vec(val, off, cp->array->get_word_size()))
	    return true;

      if (thr->ecount == 0) {
	    schedule_assign_array_word(cp->array, adr, off, val, 0);
      } else {
	    schedule_evctl(cp->array, adr, val, off, thr->event, thr->ecount);
      }

      return true;
}

/*
 * %assign/vec4/off/d <var>, <off>, <del>
 */
bool of_ASSIGN_VEC4_OFF_D(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);
      unsigned off_index = cp->bit_idx[0];
      unsigned del_index = cp->bit_idx[1];
      vvp_vector4_t val = thr->pop_vec4();

      int64_t off = thr->words[off_index].w_int;
      vvp_time64_t del = thr->words[del_index].w_uint;

	// Abort if flags[4] is set. This can happen if the calculation
	// into an index register failed.
      if (thr->flags[4] == BIT4_1)
	    return true;

      vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (cp->net->fil);
      assert(sig);

      if (!resize_rval_vec(val, off, sig->value_size()))
	    return true;

      schedule_assign_vector(ptr, off, sig->value_size(), val, del);
      return true;
}

/*
 * %assign/vec4/off/e <var>, <off>
 */
bool of_ASSIGN_VEC4_OFF_E(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);
      unsigned off_index = cp->bit_idx[0];
      vvp_vector4_t val = thr->pop_vec4();

      int64_t off = thr->words[off_index].w_int;

	// Abort if flags[4] is set. This can happen if the calculation
	// into an index register failed.
      if (thr->flags[4] == BIT4_1)
	    return true;

      vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (cp->net->fil);
      assert(sig);

      if (!resize_rval_vec(val, off, sig->value_size()))
	    return true;

      if (thr->ecount == 0) {
	    schedule_assign_vector(ptr, off, sig->value_size(), val, 0);
      } else {
	    schedule_evctl(ptr, val, off, sig->value_size(), thr->event, thr->ecount);
      }

      return true;
}

/*
 * %assign/vec4/d <var-label> <delay>
 */
bool of_ASSIGN_VEC4D(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);
      unsigned del_index = cp->bit_idx[0];
      vvp_time64_t del = thr->words[del_index].w_int;

      vvp_vector4_t value = thr->pop_vec4();

      vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (cp->net->fil);
      assert(sig);

      schedule_assign_vector(ptr, 0, sig->value_size(), value, del);

      return true;
}

/*
 * %assign/vec4/e <var-label>
 */
bool of_ASSIGN_VEC4E(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);
      vvp_vector4_t value = thr->pop_vec4();

      vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (cp->net->fil);
      assert(sig);

      if (thr->ecount == 0) {
	    schedule_assign_vector(ptr, 0, sig->value_size(), value, 0);
      } else {
	    schedule_evctl(ptr, value, 0, sig->value_size(), thr->event, thr->ecount);
      }

      return true;
}

/*
 * This is %assign/wr <vpi-label>, <delay>
 *
 * This assigns (after a delay) a value to a real variable. Use the
 * vpi_put_value function to do the assign, with the delay written
 * into the vpiInertialDelay carrying the desired delay.
 */
bool of_ASSIGN_WR(vthread_t thr, vvp_code_t cp)
{
      unsigned delay = cp->bit_idx[0];
      double value = thr->pop_real();
      s_vpi_time del;

      del.type = vpiSimTime;
      vpip_time_to_timestruct(&del, delay);

      __vpiHandle*tmp = cp->handle;

      t_vpi_value val;
      val.format = vpiRealVal;
      val.value.real = value;
      vpi_put_value(tmp, &val, &del, vpiTransportDelay);

      return true;
}

bool of_ASSIGN_WRD(vthread_t thr, vvp_code_t cp)
{
      vvp_time64_t delay = thr->words[cp->bit_idx[0]].w_uint;
      double value = thr->pop_real();
      s_vpi_time del;

      del.type = vpiSimTime;
      vpip_time_to_timestruct(&del, delay);

      __vpiHandle*tmp = cp->handle;

      t_vpi_value val;
      val.format = vpiRealVal;
      val.value.real = value;
      vpi_put_value(tmp, &val, &del, vpiTransportDelay);

      return true;
}

bool of_ASSIGN_WRE(vthread_t thr, vvp_code_t cp)
{
      assert(thr->event != 0);
      double value = thr->pop_real();
      __vpiHandle*tmp = cp->handle;

	// If the count is zero then just put the value.
      if (thr->ecount == 0) {
	    t_vpi_value val;

	    val.format = vpiRealVal;
	    val.value.real = value;
	    vpi_put_value(tmp, &val, 0, vpiNoDelay);
      } else {
	    schedule_evctl(tmp, value, thr->event, thr->ecount);
      }

      thr->event = 0;
      thr->ecount = 0;

      return true;
}

bool of_BLEND(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t vala = thr->pop_vec4();
      vvp_vector4_t valb = thr->pop_vec4();
      assert(vala.size() == valb.size());

      for (unsigned idx = 0 ; idx < vala.size() ; idx += 1) {
	    vvp_bit4_t abit = vala.value(idx);
	    if (abit == valb.value(idx) && (abit == BIT4_0 || abit == BIT4_1))
		  continue;

	    vala.set_bit(idx, BIT4_X);
      }

      thr->push_vec4(vala);
      return true;
}

bool of_BLEND_OBJ(vthread_t thr, vvp_code_t)
{
      vvp_object_t f, t;
      thr->pop_object(f);
      thr->pop_object(t);
      thr->push_object((t == f) ? t : vvp_object_t());
      return true;
}

bool of_BLEND_STR(vthread_t thr, vvp_code_t)
{
      string f = thr->pop_str();
      string t = thr->pop_str();
      thr->push_str((t == f) ? t : "");
      return true;
}

bool of_BLEND_WR(vthread_t thr, vvp_code_t)
{
      double f = thr->pop_real();
      double t = thr->pop_real();
      thr->push_real((t == f) ? t : 0.0);
      return true;
}

bool of_BREAKPOINT(vthread_t, vvp_code_t)
{
      return true;
}

/*
 * %callf/void <code-label>, <scope-label>
 * Combine the %fork and %join steps for invoking a function.
 */
static bool do_callf_void(vthread_t thr, vthread_t child)
{

      if (child->parent_scope->is_automatic()) {
	      /* The context allocated for this child is the top entry
		 on the write context stack */
	    child->wt_context = thr->wt_context;
	    child->rd_context = thr->wt_context;
      }

        // Mark the function thread as a direct child of the current thread.
      child->parent = thr;
      thr->children.insert(child);
        // This should be the only child
      assert(thr->children.size()==1);

        // Execute the function. This SHOULD run the function to completion,
        // but there are some exceptional situations where it won't.
      assert(child->parent_scope->get_type_code() == vpiFunction);
      child->is_scheduled = 1;
      child->i_am_in_function = 1;
      vthread_run(child);
      running_thread = thr;

      if (child->i_have_ended) {
	    do_join(thr, child);
	    return true;
      } else {
	    thr->i_am_joining = 1;
	    return false;
      }
}

bool of_CALLF_OBJ(vthread_t thr, vvp_code_t cp)
{
      vthread_t child = vthread_new(cp->cptr2, cp->scope);
      return do_callf_void(thr, child);

      // XXXX NOT IMPLEMENTED
}

static void do_init_func_real_ret_val(vthread_t thr, vthread_t child,
				      vpiScopeFunction*scope_func)
{
      if (scope_func->func_ret_val) {
	    const vvp_signal_value*sig = dynamic_cast<vvp_signal_value*>(scope_func->func_ret_val->fil);
	    assert(sig);
	    thr->push_real(sig->real_value());
      } else {
	    thr->push_real(0.0);
      }
      child->args_real.push_back(0);
}

static void do_save_func_real_ret_val(vthread_t thr, vpiScopeFunction*scope_func)
{
      if (scope_func->func_ret_val) {
	      // We have a static function return value, so store the new value.
	    vvp_net_ptr_t ptr(scope_func->func_ret_val, 0);
	    vvp_send_real(ptr, thr->peek_real(0), thr->wt_context);
      }
}

bool of_CALLF_REAL(vthread_t thr, vvp_code_t cp)
{
      vthread_t child = vthread_new(cp->cptr2, cp->scope);

      vpiScopeFunction*scope_func = dynamic_cast<vpiScopeFunction*>(cp->scope);
      assert(scope_func);

      do_init_func_real_ret_val(thr, child, scope_func);

      bool ret = do_callf_void(thr, child);

      do_save_func_real_ret_val(thr, scope_func);

      return ret;
}

static void do_init_func_string_ret_val(vthread_t thr, vthread_t child,
				        vpiScopeFunction*scope_func)
{
      if (scope_func->func_ret_val) {
            vvp_fun_signal_string*fun = dynamic_cast<vvp_fun_signal_string*>(scope_func->func_ret_val->fun);
            assert(fun);
            const string&val = fun->get_string();
            thr->push_str(val);
      } else {
	    thr->push_str("");
      }
      child->args_str.push_back(0);
}

static void do_save_func_string_ret_val(vthread_t thr, vpiScopeFunction*scope_func)
{
      if (scope_func->func_ret_val) {
	      // We have a static function return value, so store the new value.
	    vvp_net_ptr_t ptr(scope_func->func_ret_val, 0);
	    vvp_send_string(ptr, thr->peek_str(0), thr->wt_context);
      }
}

bool of_CALLF_STR(vthread_t thr, vvp_code_t cp)
{
      vthread_t child = vthread_new(cp->cptr2, cp->scope);

      vpiScopeFunction*scope_func = dynamic_cast<vpiScopeFunction*>(cp->scope);
      assert(scope_func);

      do_init_func_string_ret_val(thr, child, scope_func);

      bool ret = do_callf_void(thr, child);

      do_save_func_string_ret_val(thr, scope_func);

      return ret;
}

static void do_init_func_vec4_ret_val(vthread_t thr, vthread_t child,
				      vpiScopeFunction*scope_func)
{
      thr->push_vec4(vvp_vector4_t(scope_func->get_func_width(), scope_func->get_func_init_val()));
      if (scope_func->func_ret_val) {
	      // We have a static function return value, so load the old value.
	    const vvp_signal_value*sig = dynamic_cast<vvp_signal_value*>(scope_func->func_ret_val->fil);
	    assert(sig);
	    sig->vec4_value(thr->peek_vec4());
      }
      child->args_vec4.push_back(0);
}

static void do_save_func_vec4_ret_val(vthread_t thr, vpiScopeFunction*scope_func)
{
      if (scope_func->func_ret_val) {
	      // We have a static function return value, so store the new value.
	    vvp_net_ptr_t ptr(scope_func->func_ret_val, 0);
	    vvp_send_vec4(ptr, thr->peek_vec4(), thr->wt_context);
      }
}

bool of_CALLF_VEC4(vthread_t thr, vvp_code_t cp)
{
      vthread_t child = vthread_new(cp->cptr2, cp->scope);

      vpiScopeFunction*scope_func = dynamic_cast<vpiScopeFunction*>(cp->scope);
      assert(scope_func);

      do_init_func_vec4_ret_val(thr, child, scope_func);

      bool ret = do_callf_void(thr, child);

      do_save_func_vec4_ret_val(thr, scope_func);

      return ret;
}

bool of_CALLF_VOID(vthread_t thr, vvp_code_t cp)
{
      vthread_t child = vthread_new(cp->cptr2, cp->scope);
      return do_callf_void(thr, child);
}

/*
 * The %cassign/link instruction connects a source node to a
 * destination node. The destination node must be a signal, as it is
 * marked with the source of the cassign so that it may later be
 * unlinked without specifically knowing the source that this
 * instruction used.
 */
bool of_CASSIGN_LINK(vthread_t, vvp_code_t cp)
{
      vvp_net_t*dst = cp->net;
      vvp_net_t*src = cp->net2;

      vvp_fun_signal_base*sig
	    = dynamic_cast<vvp_fun_signal_base*>(dst->fun);
      assert(sig);

	/* Any previous continuous assign should have been removed already. */
      assert(sig->cassign_link == 0);

      sig->cassign_link = src;

	/* Link the output of the src to the port[1] (the cassign
	   port) of the destination. */
      vvp_net_ptr_t dst_ptr (dst, 1);
      src->link(dst_ptr);

      return true;
}

/*
 * If there is an existing continuous assign linked to the destination
 * node, unlink it. This must be done before applying a new continuous
 * assign, otherwise the initial assigned value will be propagated to
 * any other nodes driven by the old continuous assign source.
 */
static void cassign_unlink(vvp_net_t*dst)
{
      vvp_fun_signal_base*sig
	    = dynamic_cast<vvp_fun_signal_base*>(dst->fun);
      assert(sig);

      if (sig->cassign_link == 0)
	    return;

      vvp_net_ptr_t tmp (dst, 1);
      sig->cassign_link->unlink(tmp);
      sig->cassign_link = 0;
}

/*
 * The %cassign/v instruction invokes a continuous assign of a
 * constant value to a signal. The instruction arguments are:
 *
 *     %cassign/vec4 <net>;
 *
 * Where the <net> is the net label assembled into a vvp_net pointer,
 * and the <base> and <wid> are stashed in the bit_idx array.
 *
 * This instruction writes vvp_vector4_t values to port-1 of the
 * target signal.
 */
bool of_CASSIGN_VEC4(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      vvp_vector4_t value = thr->pop_vec4();

	/* Remove any previous continuous assign to this net. */
      cassign_unlink(net);

	/* Set the value into port 1 of the destination. */
      vvp_net_ptr_t ptr (net, 1);
      vvp_send_vec4(ptr, value, 0);

      return true;
}

/*
 * %cassign/vec4/off <var>, <off>
 */
bool of_CASSIGN_VEC4_OFF(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      unsigned base_idx = cp->bit_idx[0];
      long base = thr->words[base_idx].w_int;
      vvp_vector4_t value = thr->pop_vec4();
      unsigned wid = value.size();

      if (thr->flags[4] == BIT4_1)
	    return true;

	/* Remove any previous continuous assign to this net. */
      cassign_unlink(net);

      vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (net->fil);
      assert(sig);

      if (base < 0 && (wid <= (unsigned)-base))
	    return true;

      if (base >= (long)sig->value_size())
	    return true;

      if (base < 0) {
	    wid -= (unsigned) -base;
	    base = 0;
	    value.resize(wid);
      }

      if (base+wid > sig->value_size()) {
	    wid = sig->value_size() - base;
	    value.resize(wid);
      }

      vvp_net_ptr_t ptr (net, 1);
      vvp_send_vec4_pv(ptr, value, base, sig->value_size(), 0);
      return true;
}

bool of_CASSIGN_WR(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net  = cp->net;
      double value = thr->pop_real();

	/* Remove any previous continuous assign to this net. */
      cassign_unlink(net);

	/* Set the value into port 1 of the destination. */
      vvp_net_ptr_t ptr (net, 1);
      vvp_send_real(ptr, value, 0);

      return true;
}

/*
 * %cast/class <class>, <report>
 *
 * Test the object on the top of the object stack, which stays there,
 * against the class. If the object is nil, or an instance of the class
 * or of a class derived from it, write "1" into flags[4], otherwise
 * write "0". When the test fails and <report> is 1, print an error.
 */
bool of_CAST_CLASS(vthread_t thr, vvp_code_t cp)
{
      const class_type*defn = dynamic_cast<const class_type*>(cp->handle);
      assert(defn);

      vvp_object_t&obj = thr->peek_object();
      const vvp_cobject*cobj = obj.peek<vvp_cobject>();
      bool ok = obj.test_nil() || (cobj && cobj->is_a(defn));

      thr->flags[4] = ok ? BIT4_1 : BIT4_0;

      if (!ok && cp->bit_idx[0])
	    cerr << thr->get_fileline() << "Error: $cast to class "
	         << defn->class_name() << " failed, the object is not an"
		 << " instance of that class." << endl;

      return true;
}

/*
 * %cast2
 */
bool of_CAST2(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t&val = thr->peek_vec4();
      unsigned wid = val.size();

      for (unsigned idx = 0 ; idx < wid ; idx += 1) {
	    switch (val.value(idx)) {
		case BIT4_0:
		case BIT4_1:
		  break;
		default:
		  val.set_bit(idx, BIT4_0);
		  break;
	    }
      }

      return true;
}

bool do_cast_vec_dar(vthread_t thr, vvp_code_t cp, bool as_vec4)
{
      unsigned wid = cp->number;

      vvp_object_t obj;
      thr->pop_object(obj);

      vvp_darray*darray = obj.peek<vvp_darray>();
      assert(darray);

      vvp_vector4_t vec = darray->get_bitstream(as_vec4);
      if (vec.size() != wid) {
	    cerr << thr->get_fileline()
	         << "VVP error: size mismatch when casting dynamic array to vector." << endl;
            thr->push_vec4(vvp_vector4_t(wid));
            schedule_stop(0);
            return false;
      }
      thr->push_vec4(vec);
      return true;
}

/*
 * %cast/vec2/dar <wid>
 */
bool of_CAST_VEC2_DAR(vthread_t thr, vvp_code_t cp)
{
      return do_cast_vec_dar(thr, cp, false);
}

/*
 * %cast/vec4/dar <wid>
 */
bool of_CAST_VEC4_DAR(vthread_t thr, vvp_code_t cp)
{
      return do_cast_vec_dar(thr, cp, true);
}

/*
 * %cast/vec4/str <wid>
 */
bool of_CAST_VEC4_STR(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;
      string str = thr->pop_str();

      vvp_vector4_t vec(wid, BIT4_0);

      if (wid != 8*str.length()) {
	    cerr << thr->get_fileline()
	         << "VVP error: size mismatch when casting string to vector." << endl;
            thr->push_vec4(vec);
            schedule_stop(0);
            return false;
      }

      unsigned sdx = 0;
      unsigned vdx = wid;
      while (vdx > 0) {
            char ch = str[sdx++];
            vdx -= 8;
            for (unsigned bdx = 0; bdx < 8; bdx += 1) {
                  if (ch & 1)
                        vec.set_bit(vdx+bdx, BIT4_1);
                  ch >>= 1;
            }
      }

      thr->push_vec4(vec);
      return true;
}

static void do_CMPE(vthread_t thr, const vvp_vector4_t&lval, const vvp_vector4_t&rval)
{
      assert(rval.size() == lval.size());

      if (lval.has_xz() || rval.has_xz()) {

	    unsigned wid = lval.size();
	    vvp_bit4_t eq  = BIT4_1;
	    vvp_bit4_t eeq = BIT4_1;

	    for (unsigned idx = 0 ; idx < wid ; idx += 1) {
		  vvp_bit4_t lv = lval.value(idx);
		  vvp_bit4_t rv = rval.value(idx);

		  if (lv != rv)
			eeq = BIT4_0;

		  if (eq==BIT4_1 && (bit4_is_xz(lv) || bit4_is_xz(rv)))
			eq = BIT4_X;
		  if ((lv == BIT4_0) && (rv==BIT4_1))
			eq = BIT4_0;
		  if ((lv == BIT4_1) && (rv==BIT4_0))
			eq = BIT4_0;

		  if (eq == BIT4_0)
			break;
	    }

	    thr->flags[4] = eq;
	    thr->flags[6] = eeq;

      } else {
	      // If there are no XZ bits anywhere, then the results of
	      // == match the === test.
	    thr->flags[4] = thr->flags[6] = (lval.eeq(rval)? BIT4_1 : BIT4_0);
      }
}

/*
 *  %cmp/e
 *
 * Pop the operands from the stack, and do not replace them. The
 * results are written to flag bits:
 *
 *	4: eq  (equal)
 *
 *	6: eeq (case equal)
 */
bool of_CMPE(vthread_t thr, vvp_code_t)
{
	// We are going to pop these and push nothing in their
	// place, but for now it is more efficient to use a constant
	// reference. When we finish, pop the stack without copies.
      const vvp_vector4_t&rval = thr->peek_vec4(0);
      const vvp_vector4_t&lval = thr->peek_vec4(1);

      do_CMPE(thr, lval, rval);

      thr->pop_vec4(2);
      return true;
}

bool of_CMPNE(vthread_t thr, vvp_code_t)
{
	// We are going to pop these and push nothing in their
	// place, but for now it is more efficient to use a constant
	// reference. When we finish, pop the stack without copies.
      const vvp_vector4_t&rval = thr->peek_vec4(0);
      const vvp_vector4_t&lval = thr->peek_vec4(1);

      do_CMPE(thr, lval, rval);

      thr->flags[4] =  ~thr->flags[4];
      thr->flags[6] =  ~thr->flags[6];

      thr->pop_vec4(2);
      return true;
}

/*
 * %cmp/obj
 * Compare the top two objects on the object stack for identity. Write
 * "1" into flags[4] if they are the same object (or both nil), otherwise
 * "0". Neither object is popped.
 */
bool of_CMPOBJ(vthread_t thr, vvp_code_t)
{
      const vvp_object_t&a = thr->peek_object(0);
      const vvp_object_t&b = thr->peek_object(1);
      thr->flags[4] = (a == b) ? BIT4_1 : BIT4_0;
      return true;
}

/*
 * %cmpi/e <vala>, <valb>, <wid>
 *
 * Pop1 operand, get the other operand from the arguments.
 */
bool of_CMPIE(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      const vvp_vector4_t&lval = thr->peek_vec4();

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t rval (wid, BIT4_0);
      get_immediate_rval (cp, rval);

      do_CMPE(thr, lval, rval);

      thr->pop_vec4(1);
      return true;
}

bool of_CMPINE(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      const vvp_vector4_t&lval = thr->peek_vec4();

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t rval (wid, BIT4_0);
      get_immediate_rval (cp, rval);

      do_CMPE(thr, lval, rval);

      thr->flags[4] =  ~thr->flags[4];
      thr->flags[6] =  ~thr->flags[6];

      thr->pop_vec4(1);
      return true;
}



static void do_CMPS(vthread_t thr, const vvp_vector4_t&lval, const vvp_vector4_t&rval)
{
      assert(rval.size() == lval.size());

	// If either value has XZ bits, then the eq and lt values are
	// known already to be X. Just calculate the eeq result as a
	// special case and short circuit the rest of the compare.
      if (lval.has_xz() || rval.has_xz()) {
	    thr->flags[4] = BIT4_X; // eq
	    thr->flags[5] = BIT4_X; // lt
	    thr->flags[6] = lval.eeq(rval)? BIT4_1 : BIT4_0;
	    return;
      }

	// Past this point, we know we are dealing only with fully
	// defined values.
      unsigned wid = lval.size();

      const vvp_bit4_t sig1 = lval.value(wid-1);
      const vvp_bit4_t sig2 = rval.value(wid-1);

	// If the lval is <0 and the rval is >=0, then we know the result.
      if ((sig1 == BIT4_1) && (sig2 == BIT4_0)) {
	    thr->flags[4] = BIT4_0; // eq;
	    thr->flags[5] = BIT4_1; // lt;
	    thr->flags[6] = BIT4_0; // eeq
	    return;
      }

	// If the lval is >=0 and the rval is <0, then we know the result.
      if ((sig1 == BIT4_0) && (sig2 == BIT4_1)) {
	    thr->flags[4] = BIT4_0; // eq;
	    thr->flags[5] = BIT4_0; // lt;
	    thr->flags[6] = BIT4_0; // eeq
	    return;
      }

	// The values have the same sign, so we have to look at the
	// actual value. Scan from the MSB down. As soon as we find a
	// bit that differs, we know the result.

      for (unsigned idx = 1 ;  idx < wid ;  idx += 1) {
	    vvp_bit4_t lv = lval.value(wid-1-idx);
	    vvp_bit4_t rv = rval.value(wid-1-idx);

	    if (lv == rv)
		  continue;

	    thr->flags[4] = BIT4_0; // eq
	    thr->flags[6] = BIT4_0; // eeq

	    if (lv==BIT4_0) {
		  thr->flags[5] = BIT4_1; // lt
	    } else {
		  thr->flags[5] = BIT4_0; // lt
	    }
	    return;
      }

	// If we survive the loop above, then the values must be equal.
      thr->flags[4] = BIT4_1;
      thr->flags[5] = BIT4_0;
      thr->flags[6] = BIT4_1;
}

/*
 *  %cmp/s
 *
 * Pop the operands from the stack, and do not replace them. The
 * results are written to flag bits:
 *
 *	4: eq  (equal)
 *	5: lt  (less than)
 *	6: eeq (case equal)
 */
bool of_CMPS(vthread_t thr, vvp_code_t)
{
	// We are going to pop these and push nothing in their
	// place, but for now it is more efficient to use a constant
	// reference. When we finish, pop the stack without copies.
      const vvp_vector4_t&rval = thr->peek_vec4(0);
      const vvp_vector4_t&lval = thr->peek_vec4(1);

      do_CMPS(thr, lval, rval);

      thr->pop_vec4(2);
      return true;
}

/*
 * %cmpi/s <vala>, <valb>, <wid>
 *
 * Pop1 operand, get the other operand from the arguments.
 */
bool of_CMPIS(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      const vvp_vector4_t&lval = thr->peek_vec4();

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t rval (wid, BIT4_0);
      get_immediate_rval (cp, rval);

      do_CMPS(thr, lval, rval);

      thr->pop_vec4(1);
      return true;
}

bool of_CMPSTR(vthread_t thr, vvp_code_t)
{
      string re = thr->pop_str();
      string le = thr->pop_str();

      int rc = strcmp(le.c_str(), re.c_str());

      vvp_bit4_t eq;
      vvp_bit4_t lt;

      if (rc == 0) {
	    eq = BIT4_1;
	    lt = BIT4_0;
      } else if (rc < 0) {
	    eq = BIT4_0;
	    lt = BIT4_1;
      } else {
	    eq = BIT4_0;
	    lt = BIT4_0;
      }

      thr->flags[4] = eq;
      thr->flags[5] = lt;

      return true;
}

static void of_CMPU_the_hard_way(vthread_t thr, unsigned wid,
				 const vvp_vector4_t&lval,
				 const vvp_vector4_t&rval)
{
      vvp_bit4_t eq = BIT4_1;
      vvp_bit4_t eeq = BIT4_1;

      for (unsigned idx = 0 ;  idx < wid ;  idx += 1) {
	    vvp_bit4_t lv = lval.value(idx);
	    vvp_bit4_t rv = rval.value(idx);

	    if (lv != rv)
		  eeq = BIT4_0;

	    if (eq==BIT4_1 && (bit4_is_xz(lv) || bit4_is_xz(rv)))
		  eq = BIT4_X;
	    if ((lv == BIT4_0) && (rv==BIT4_1))
		  eq = BIT4_0;
	    if ((lv == BIT4_1) && (rv==BIT4_0))
		  eq = BIT4_0;

	    if (eq == BIT4_0)
		  break;

      }

      thr->flags[4] = eq;
      thr->flags[5] = BIT4_X;
      thr->flags[6] = eeq;
}

static void do_CMPU(vthread_t thr, const vvp_vector4_t&lval, const vvp_vector4_t&rval)
{
      vvp_bit4_t eq = BIT4_1;
      vvp_bit4_t lt = BIT4_0;

      if (rval.size() != lval.size()) {
	    cerr << thr->get_fileline()
	         << "VVP ERROR: %cmp/u operand width mismatch: lval=" << lval
		 << ", rval=" << rval << endl;
      }
      assert(rval.size() == lval.size());
      unsigned wid = lval.size();

      unsigned long*larray = lval.subarray(0,wid);
      if (larray == 0) return of_CMPU_the_hard_way(thr, wid, lval, rval);

      unsigned long*rarray = rval.subarray(0,wid);
      if (rarray == 0) {
	    delete[]larray;
	    return of_CMPU_the_hard_way(thr, wid, lval, rval);
      }

      unsigned words = (wid+CPU_WORD_BITS-1) / CPU_WORD_BITS;

      for (unsigned wdx = 0 ; wdx < words ; wdx += 1) {
	    if (larray[wdx] == rarray[wdx])
		  continue;

	    eq = BIT4_0;
	    if (larray[wdx] < rarray[wdx])
		  lt = BIT4_1;
	    else
		  lt = BIT4_0;
      }

      delete[]larray;
      delete[]rarray;

      thr->flags[4] = eq;
      thr->flags[5] = lt;
      thr->flags[6] = eq;
}

bool of_CMPU(vthread_t thr, vvp_code_t)
{

      const vvp_vector4_t&rval = thr->peek_vec4(0);
      const vvp_vector4_t&lval = thr->peek_vec4(1);

      do_CMPU(thr, lval, rval);

      thr->pop_vec4(2);
      return true;
}

/*
 * %cmpi/u <vala>, <valb>, <wid>
 *
 * Pop1 operand, get the other operand from the arguments.
 */
bool of_CMPIU(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      const vvp_vector4_t&lval = thr->peek_vec4();

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t rval (wid, BIT4_0);
      get_immediate_rval (cp, rval);

      do_CMPU(thr, lval, rval);

      thr->pop_vec4(1);
      return true;
}


/*
 * %cmp/x
 */
bool of_CMPX(vthread_t thr, vvp_code_t)
{
      vvp_bit4_t eq = BIT4_1;
      vvp_vector4_t rval = thr->pop_vec4();
      vvp_vector4_t lval = thr->pop_vec4();

      assert(rval.size() == lval.size());
      unsigned wid = lval.size();

      for (unsigned idx = 0 ; idx < wid ; idx += 1) {
	    vvp_bit4_t lv = lval.value(idx);
	    vvp_bit4_t rv = rval.value(idx);
	    if ((lv != rv) && !bit4_is_xz(lv) && !bit4_is_xz(rv)) {
		  eq = BIT4_0;
		  break;
	    }
      }

      thr->flags[4] = eq;
      return true;
}

static void do_CMPWE(vthread_t thr, const vvp_vector4_t&lval, const vvp_vector4_t&rval)
{
      assert(rval.size() == lval.size());

      if (lval.has_xz() || rval.has_xz()) {

	    unsigned wid = lval.size();
	    vvp_bit4_t eq  = BIT4_1;

	    for (unsigned idx = 0 ; idx < wid ; idx += 1) {
		  vvp_bit4_t lv = lval.value(idx);
		  vvp_bit4_t rv = rval.value(idx);

		  if (bit4_is_xz(rv))
			continue;
		  if ((eq == BIT4_1) && bit4_is_xz(lv))
			eq = BIT4_X;
		  if ((lv == BIT4_0) && (rv==BIT4_1))
			eq = BIT4_0;
		  if ((lv == BIT4_1) && (rv==BIT4_0))
			eq = BIT4_0;

		  if (eq == BIT4_0)
			break;
	    }

	    thr->flags[4] = eq;

      } else {
	      // If there are no XZ bits anywhere, then the results of
	      // ==? match the === test.
	    thr->flags[4] = (lval.eeq(rval)? BIT4_1 : BIT4_0);
      }
}

bool of_CMPWE(vthread_t thr, vvp_code_t)
{
	// We are going to pop these and push nothing in their
	// place, but for now it is more efficient to use a constant
	// reference. When we finish, pop the stack without copies.
      const vvp_vector4_t&rval = thr->peek_vec4(0);
      const vvp_vector4_t&lval = thr->peek_vec4(1);

      do_CMPWE(thr, lval, rval);

      thr->pop_vec4(2);
      return true;
}

bool of_CMPWNE(vthread_t thr, vvp_code_t)
{
	// We are going to pop these and push nothing in their
	// place, but for now it is more efficient to use a constant
	// reference. When we finish, pop the stack without copies.
      const vvp_vector4_t&rval = thr->peek_vec4(0);
      const vvp_vector4_t&lval = thr->peek_vec4(1);

      do_CMPWE(thr, lval, rval);

      thr->flags[4] =  ~thr->flags[4];

      thr->pop_vec4(2);
      return true;
}

bool of_CMPWR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();

      vvp_bit4_t eq = (l == r)? BIT4_1 : BIT4_0;
      vvp_bit4_t lt = (l <  r)? BIT4_1 : BIT4_0;

      thr->flags[4] = eq;
      thr->flags[5] = lt;

      return true;
}

/*
 * %cmp/z
 */
bool of_CMPZ(vthread_t thr, vvp_code_t)
{
      vvp_bit4_t eq = BIT4_1;
      vvp_vector4_t rval = thr->pop_vec4();
      vvp_vector4_t lval = thr->pop_vec4();

      assert(rval.size() == lval.size());
      unsigned wid = lval.size();

      for (unsigned idx = 0 ; idx < wid ; idx += 1) {
	    vvp_bit4_t lv = lval.value(idx);
	    vvp_bit4_t rv = rval.value(idx);
	    if ((lv != rv) && (rv != BIT4_Z) && (lv != BIT4_Z)) {
		  eq = BIT4_0;
		  break;
	    }
      }

      thr->flags[4] = eq;
      return true;
}

/*
 *  %concat/str;
 */
bool of_CONCAT_STR(vthread_t thr, vvp_code_t)
{
      string text = thr->pop_str();
      thr->peek_str(0).append(text);
      return true;
}

/*
 *  %concati/str <string>;
 */
bool of_CONCATI_STR(vthread_t thr, vvp_code_t cp)
{
      const char*text = cp->text;
      thr->peek_str(0).append(filter_string(text));
      return true;
}

/*
 * %concat/vec4
 */
bool of_CONCAT_VEC4(vthread_t thr, vvp_code_t)
{
      const vvp_vector4_t&lsb = thr->peek_vec4(0);
      const vvp_vector4_t&msb = thr->peek_vec4(1);

	// The result is the size of the top two vectors in the stack.
      vvp_vector4_t res (msb.size() + lsb.size(), BIT4_X);

	// Build up the result.
      res.set_vec(0, lsb);
      res.set_vec(lsb.size(), msb);

	// Rearrange the stack to pop the inputs and push the
	// result. Do that by actually popping only 1 stack position
	// and replacing the new top with the new value.
      thr->pop_vec4(1);
      thr->peek_vec4() = res;

      return true;
}

/*
 * %concati/vec4 <vala>, <valb>, <wid>
 *
 * Concat the immediate value to the LOW bits of the concatenation.
 * Get the HIGH bits from the top of the vec4 stack.
 */
bool of_CONCATI_VEC4(vthread_t thr, vvp_code_t cp)
{
      unsigned wid  = cp->number;

      vvp_vector4_t&msb = thr->peek_vec4();

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t lsb (wid, BIT4_0);
      get_immediate_rval (cp, lsb);

      vvp_vector4_t res (msb.size()+lsb.size(), BIT4_X);
      res.set_vec(0, lsb);
      res.set_vec(lsb.size(), msb);

      msb = res;
      return true;
}

/*
 * %cvt/rv
 */
bool of_CVT_RV(vthread_t thr, vvp_code_t)
{
      double val;
      vvp_vector4_t val4 = thr->pop_vec4();
      vector4_to_value(val4, val, false);
      thr->push_real(val);
      return true;
}

/*
 * %cvt/rv/s
 */
bool of_CVT_RV_S(vthread_t thr, vvp_code_t)
{
      double val;
      vvp_vector4_t val4 = thr->pop_vec4();
      vector4_to_value(val4, val, true);
      thr->push_real(val);
      return true;
}

/*
 * %cvt/sr <idx>
 * Pop the top value from the real stack, convert it to a 64bit signed
 * and save it to the indexed register.
 */
bool of_CVT_SR(vthread_t thr, vvp_code_t cp)
{
      double r = thr->pop_real();
      thr->words[cp->bit_idx[0]].w_int = i64round(r);

      return true;
}

/*
 * %cvt/ur <idx>
 */
bool of_CVT_UR(vthread_t thr, vvp_code_t cp)
{
      double r = thr->pop_real();
      thr->words[cp->bit_idx[0]].w_uint = vlg_round_to_u64(r);

      return true;
}

/*
 * %cvt/vr <wid>
 */
bool of_CVT_VR(vthread_t thr, vvp_code_t cp)
{
      double r = thr->pop_real();
      unsigned wid = cp->number;

      vvp_vector4_t tmp(wid, r);
      thr->push_vec4(tmp);
      return true;
}

/*
 * This implements the %deassign instruction. All we do is write a
 * long(1) to port-3 of the addressed net. This turns off an active
 * continuous assign activated by %cassign/v
 */
bool of_DEASSIGN(vthread_t, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      unsigned base  = cp->bit_idx[0];
      unsigned width = cp->bit_idx[1];

      vvp_signal_value*fil = dynamic_cast<vvp_signal_value*> (net->fil);
      assert(fil);
      vvp_fun_signal_vec*sig = dynamic_cast<vvp_fun_signal_vec*>(net->fun);
      assert(sig);

      if (base >= fil->value_size()) return true;
      if (base+width > fil->value_size()) width = fil->value_size() - base;

      bool full_sig = base == 0 && width == fil->value_size();

	// This is the net that is forcing me...
      if (vvp_net_t*src = sig->cassign_link) {
	    if (! full_sig) {
		  fprintf(stderr, "Sorry: when a signal is assigning a "
		          "register, I cannot deassign part of it.\n");
		  exit(1);
	    }
	      // And this is the pointer to be removed.
	    vvp_net_ptr_t dst_ptr (net, 1);
	    src->unlink(dst_ptr);
	    sig->cassign_link = 0;
      }

	/* Do we release all or part of the net? */
      if (full_sig) {
	    sig->deassign();
      } else {
	    sig->deassign_pv(base, width);
      }

      return true;
}

bool of_DEASSIGN_WR(vthread_t, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_fun_signal_real*sig = dynamic_cast<vvp_fun_signal_real*>(net->fun);
      assert(sig);

	// This is the net that is forcing me...
      if (vvp_net_t*src = sig->cassign_link) {
	      // And this is the pointer to be removed.
	    vvp_net_ptr_t dst_ptr (net, 1);
	    src->unlink(dst_ptr);
	    sig->cassign_link = 0;
      }

      sig->deassign();

      return true;
}

/*
 * %debug/thr
 */
bool of_DEBUG_THR(vthread_t thr, vvp_code_t cp)
{
      const char*text = cp->text;
      thr->debug_dump(cerr, text);
      return true;
}

/*
 * The delay takes two 32bit numbers to make up a 64bit time.
 *
 *   %delay <low>, <hig>
 */
bool of_DELAY(vthread_t thr, vvp_code_t cp)
{
      vvp_time64_t low = cp->bit_idx[0];
      vvp_time64_t hig = cp->bit_idx[1];

      vvp_time64_t delay = (hig << 32) | low;

      if (delay == 0) schedule_inactive(thr);
      else schedule_vthread(thr, delay);
      return false;
}

bool of_DELAYX(vthread_t thr, vvp_code_t cp)
{
      vvp_time64_t delay;

      assert(cp->number < vthread_s::WORDS_COUNT);
      delay = thr->words[cp->number].w_uint;
      if (delay == 0) schedule_inactive(thr);
      else schedule_vthread(thr, delay);
      return false;
}

bool of_DELETE_ELEM(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      int64_t idx_val = thr->words[3].w_int;
      if (thr->flags[4] == BIT4_1) {
	    cerr << thr->get_fileline()
	         << "Warning: skipping queue delete() with undefined index."
	         << endl;
	    return true;
      }
      if (idx_val < 0) {
	    cerr << thr->get_fileline()
	         << "Warning: skipping queue delete() with negative index."
	         << endl;
	    return true;
      }
      size_t idx = idx_val;

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*> (net->fun);
      assert(obj);

      vvp_queue*queue = obj->get_object().peek<vvp_queue>();
      if (queue == 0) {
	    cerr << thr->get_fileline()
	         << "Warning: skipping delete(" << idx
	         << ") on empty queue." << endl;
      } else {
	    size_t size = queue->get_size();
	    if (idx >= size) {
		  cerr << thr->get_fileline()
		       << "Warning: skipping out of range delete(" << idx
		       << ") on queue of size " << size << "." << endl;
	    } else {
		  queue->erase(idx);
	    }
      }

      return true;
}

/* %delete/obj <label>
 *
 * This operator works by assigning a nil to the target object. This
 * causes any value that might be there to be garbage collected, thus
 * deleting the object.
 */
bool of_DELETE_OBJ(vthread_t thr, vvp_code_t cp)
{
	/* set the value into port 0 of the destination. */
      vvp_net_ptr_t ptr (cp->net, 0);
      vvp_send_object(ptr, vvp_object_t(), thr->wt_context);

      return true;
}

/* %reverse/obj <label>
 * Reverse element order of the queue or dynamic array object at this net.
 */
bool of_REVERSE_OBJ(vthread_t /*thr*/, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);

      vvp_object_t stor = obj->get_object();
      if (stor.test_nil()) return true;

	/* Match other queue ops: peek queues before vvp_darray so concrete
	   queue types dispatch reverse_elems() correctly. */
      if (vvp_queue* queue = stor.peek<vvp_queue>()) {
	    queue->reverse_elems();
	    return true;
      }

      vvp_darray*darray = stor.peek<vvp_darray>();
      assert(darray);
      darray->reverse_elems();

      return true;
}

/* %reverse/prop/obj <property-index>
 * Reverse queue/darray property storage inside the class object on stack top.
 */
bool of_REVERSE_PROP_OBJ(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t arr_obj;
      cobj->get_object(pid, arr_obj, 0);
      if (arr_obj.test_nil()) return true;

      if (vvp_queue* queue = arr_obj.peek<vvp_queue>()) {
	    queue->reverse_elems();
	    return true;
      }

      vvp_darray*darray = arr_obj.peek<vvp_darray>();
      assert(darray);
      darray->reverse_elems();

      return true;
}

/* %sort/key <flags>: bit 0 selects descending order, bit 1 signed keys. */
bool of_SORT_KEY(vthread_t thr, vvp_code_t cp)
{
      vvp_object_t values_obj, keys_obj;
      thr->pop_object(values_obj);
      thr->pop_object(keys_obj);
      if (values_obj.test_nil()) return true;

      vvp_darray*values = values_obj.peek<vvp_darray>();
      assert(values);
      bool descending = cp->number & 1;
      if (vvp_queue_vec4*vkeys = keys_obj.peek<vvp_queue_vec4>()) {
	    vkeys->sort_values(*values, descending, cp->number & 2);
      } else if (vvp_queue_real*rkeys = keys_obj.peek<vvp_queue_real>()) {
	    rkeys->sort_values(*values, descending);
      } else if (vvp_queue_string*skeys = keys_obj.peek<vvp_queue_string>()) {
	    skeys->sort_values(*values, descending);
      } else {
	    assert(0);
      }
      return true;
}

/*
 * Array ordering methods on a fixed-size unpacked array. Vector4 arrays
 * live in vals4; other element types use a vvp_darray storage that already
 * implements the ordering operations for dynamic arrays. Reuse those.
 */
static void array_fixed_word_change(__vpiArray*arr)
{
      for (unsigned i = 0 ; i < arr->get_size() ; i += 1)
	    arr->word_change(i);
}

static void array_fixed_v4_to_tmp(__vpiArray*arr, vvp_darray_vec4&tmp)
{
      unsigned n = arr->get_size();
      for (unsigned i = 0 ; i < n ; i += 1)
	    tmp.set_word(i, arr->vals4->get_word(i));
}

static void array_fixed_tmp_to_v4(__vpiArray*arr, vvp_darray_vec4&tmp)
{
      unsigned n = arr->get_size();
      for (unsigned i = 0 ; i < n ; i += 1) {
	    vvp_vector4_t word;
	    tmp.get_word(i, word);
	    arr->vals4->set_word(i, word);
      }
}

bool of_ARRAY_REVERSE(vthread_t /*thr*/, vvp_code_t cp)
{
      __vpiArray*arr = cp->array;
      if (arr->vals4) {
	    unsigned n = arr->get_size();
	    for (unsigned i = 0 ; i < n / 2 ; i += 1) {
		  vvp_vector4_t lo = arr->vals4->get_word(i);
		  arr->vals4->set_word(i, arr->vals4->get_word(n - 1 - i));
		  arr->vals4->set_word(n - 1 - i, lo);
	    }
      } else if (arr->vals) {
	    arr->vals->reverse_elems();
      }
      array_fixed_word_change(arr);
      return true;
}

bool of_ARRAY_SHUFFLE(vthread_t /*thr*/, vvp_code_t cp)
{
      __vpiArray*arr = cp->array;
      if (arr->vals4) {
	    vvp_darray_vec4 tmp(arr->get_size(), arr->vals4->width());
	    array_fixed_v4_to_tmp(arr, tmp);
	    tmp.shuffle_elems();
	    array_fixed_tmp_to_v4(arr, tmp);
      } else if (arr->vals) {
	    arr->vals->shuffle_elems();
      }
      array_fixed_word_change(arr);
      return true;
}

/* A reversed declaration range stores the leftmost element last. */
static bool array_fixed_sort_descending(const __vpiArray*arr, unsigned flags)
{
      return ((flags & 1) != 0) != arr->swap_addr;
}

bool of_ARRAY_SORT(vthread_t /*thr*/, vvp_code_t cp)
{
      __vpiArray*arr = cp->array;
      unsigned flags = cp->bit_idx[0];
      bool descending = array_fixed_sort_descending(arr, flags);
      bool is_signed = flags & 2;
      if (arr->vals4) {
	    vvp_darray_vec4 tmp(arr->get_size(), arr->vals4->width());
	    array_fixed_v4_to_tmp(arr, tmp);
	    if (is_signed) tmp.sort_elems_signed(!descending);
	    else tmp.sort_elems(!descending);
	    array_fixed_tmp_to_v4(arr, tmp);
      } else if (arr->vals) {
	    if (is_signed) arr->vals->sort_elems_signed(!descending);
	    else arr->vals->sort_elems(!descending);
      }
      array_fixed_word_change(arr);
      return true;
}

bool of_ARRAY_SORT_KEY(vthread_t thr, vvp_code_t cp)
{
      vvp_object_t keys_obj;
      thr->pop_object(keys_obj);
      __vpiArray*arr = cp->array;
      unsigned flags = cp->bit_idx[0];
      bool descending = array_fixed_sort_descending(arr, flags);

      if (arr->vals4) {
	    vvp_darray_vec4 tmp(arr->get_size(), arr->vals4->width());
	    array_fixed_v4_to_tmp(arr, tmp);
	    if (vvp_queue_vec4*vkeys = keys_obj.peek<vvp_queue_vec4>())
		  vkeys->sort_values(tmp, descending, flags & 2);
	    else if (vvp_queue_real*rkeys = keys_obj.peek<vvp_queue_real>())
		  rkeys->sort_values(tmp, descending);
	    else if (vvp_queue_string*skeys = keys_obj.peek<vvp_queue_string>())
		  skeys->sort_values(tmp, descending);
	    else assert(0);
	    array_fixed_tmp_to_v4(arr, tmp);
      } else if (arr->vals) {
	    vvp_darray*values = arr->vals;
	    if (vvp_queue_vec4*vkeys = keys_obj.peek<vvp_queue_vec4>())
		  vkeys->sort_values(*values, descending, flags & 2);
	    else if (vvp_queue_real*rkeys = keys_obj.peek<vvp_queue_real>())
		  rkeys->sort_values(*values, descending);
	    else if (vvp_queue_string*skeys = keys_obj.peek<vvp_queue_string>())
		  skeys->sort_values(*values, descending);
	    else assert(0);
      }
      array_fixed_word_change(arr);
      return true;
}

/* %sort/obj — ascending sort */
bool of_SORT_OBJ(vthread_t /*thr*/, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);

      vvp_object_t stor = obj->get_object();
      if (stor.test_nil()) return true;

      if (vvp_queue* queue = stor.peek<vvp_queue>()) {
	    queue->sort_elems(true);
	    return true;
      }

      vvp_darray*darray = stor.peek<vvp_darray>();
      assert(darray);
      darray->sort_elems(true);

      return true;
}

/* %sort/prop/obj */
bool of_SORT_PROP_OBJ(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t arr_obj;
      cobj->get_object(pid, arr_obj, 0);
      if (arr_obj.test_nil()) return true;

      if (vvp_queue* queue = arr_obj.peek<vvp_queue>()) {
	    queue->sort_elems(true);
	    return true;
      }

      vvp_darray*darray = arr_obj.peek<vvp_darray>();
      assert(darray);
      darray->sort_elems(true);

      return true;
}

/* %rsort/obj — descending sort */
bool of_RSORT_OBJ(vthread_t /*thr*/, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);

      vvp_object_t stor = obj->get_object();
      if (stor.test_nil()) return true;

      if (vvp_queue* queue = stor.peek<vvp_queue>()) {
	    queue->sort_elems(false);
	    return true;
      }

      vvp_darray*darray = stor.peek<vvp_darray>();
      assert(darray);
      darray->sort_elems(false);

      return true;
}

/* %rsort/prop/obj */
bool of_RSORT_PROP_OBJ(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t arr_obj;
      cobj->get_object(pid, arr_obj, 0);
      if (arr_obj.test_nil()) return true;

      if (vvp_queue* queue = arr_obj.peek<vvp_queue>()) {
	    queue->sort_elems(false);
	    return true;
      }

      vvp_darray*darray = arr_obj.peek<vvp_darray>();
      assert(darray);
      darray->sort_elems(false);

      return true;
}

/* %sort/obj/s: ascending sort, signed elements */
bool of_SORT_OBJ_S(vthread_t /*thr*/, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);

      vvp_object_t stor = obj->get_object();
      if (stor.test_nil()) return true;

      if (vvp_queue* queue = stor.peek<vvp_queue>()) {
	    queue->sort_elems_signed(true);
	    return true;
      }

      vvp_darray*darray = stor.peek<vvp_darray>();
      assert(darray);
      darray->sort_elems_signed(true);

      return true;
}

/* %sort/prop/obj/s */
bool of_SORT_PROP_OBJ_S(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t arr_obj;
      cobj->get_object(pid, arr_obj, 0);
      if (arr_obj.test_nil()) return true;

      if (vvp_queue* queue = arr_obj.peek<vvp_queue>()) {
	    queue->sort_elems_signed(true);
	    return true;
      }

      vvp_darray*darray = arr_obj.peek<vvp_darray>();
      assert(darray);
      darray->sort_elems_signed(true);

      return true;
}

/* %rsort/obj/s: descending sort, signed elements */
bool of_RSORT_OBJ_S(vthread_t /*thr*/, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);

      vvp_object_t stor = obj->get_object();
      if (stor.test_nil()) return true;

      if (vvp_queue* queue = stor.peek<vvp_queue>()) {
	    queue->sort_elems_signed(false);
	    return true;
      }

      vvp_darray*darray = stor.peek<vvp_darray>();
      assert(darray);
      darray->sort_elems_signed(false);

      return true;
}

/* %rsort/prop/obj/s */
bool of_RSORT_PROP_OBJ_S(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t arr_obj;
      cobj->get_object(pid, arr_obj, 0);
      if (arr_obj.test_nil()) return true;

      if (vvp_queue* queue = arr_obj.peek<vvp_queue>()) {
	    queue->sort_elems_signed(false);
	    return true;
      }

      vvp_darray*darray = arr_obj.peek<vvp_darray>();
      assert(darray);
      darray->sort_elems_signed(false);

      return true;
}

/* %shuffle/obj */
bool of_SHUFFLE_OBJ(vthread_t /*thr*/, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);

      vvp_object_t stor = obj->get_object();
      if (stor.test_nil()) return true;

      if (vvp_queue* queue = stor.peek<vvp_queue>()) {
	    queue->shuffle_elems();
	    return true;
      }

      vvp_darray*darray = stor.peek<vvp_darray>();
      assert(darray);
      darray->shuffle_elems();

      return true;
}

/* %shuffle/prop/obj */
bool of_SHUFFLE_PROP_OBJ(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t arr_obj;
      cobj->get_object(pid, arr_obj, 0);
      if (arr_obj.test_nil()) return true;

      if (vvp_queue* queue = arr_obj.peek<vvp_queue>()) {
	    queue->shuffle_elems();
	    return true;
      }

      vvp_darray*darray = arr_obj.peek<vvp_darray>();
      assert(darray);
      darray->shuffle_elems();

      return true;
}

/* %delete/tail <label>, idx
 *
 * Remove all elements after the one specified.
 */
bool of_DELETE_TAIL(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*> (net->fun);
      assert(obj);

      if (obj->get_object().test_nil()) return true;
      vvp_queue*queue = obj->get_object().peek<vvp_queue>();
      assert(queue);

      unsigned idx = thr->words[cp->bit_idx[0]].w_int;
      queue->erase_tail(idx);

      return true;
}

/*
 * A thread that waits in a %wait/obj is in the list of threads of the
 * event object on top of its object stack. When such a thread is
 * disabled, take it out of that list. Otherwise the dead thread would
 * hold the event, and the event the thread, until the event is
 * triggered, which may never happen.
 */
static void leave_event_object(vthread_t thr)
{
      if (! thr->waiting_for_event) return;
      if (thr->object_stack_empty()) return;

      vvp_event_object*event = thr->peek_object().peek<vvp_event_object>();
      if (event == 0) return;

      for (vthread_t*cur = &event->waiting_threads()
		 ; *cur ; cur = &(*cur)->wait_next) {
	    if (*cur != thr) continue;
	    *cur = thr->wait_next;
	    thr->wait_next = 0;
	    thr->waiting_for_event = 0;
	    return;
      }
}

static bool do_disable(vthread_t thr, vthread_t match)
{
      bool flag = false;

	/* Pull the target thread out of its scope if needed. */
      thr->parent_scope->threads.erase(thr);

	/* Turn the thread off by setting is program counter to
	   zero and setting an OFF bit. */
      thr->pc = codespace_null();
      thr->i_was_disabled = 1;
      thr->i_have_ended = 1;

      leave_event_object(thr);

	/* Turn off all the children of the thread. Simulate a %join
	   for as many times as needed to clear the results of all the
	   %forks that this thread has done. */
      while (! thr->children.empty()) {

	    vthread_t tmp = *(thr->children.begin());
	    assert(tmp);
	    assert(tmp->parent == thr);
	    thr->i_am_joining = 0;
	    if (do_disable(tmp, match))
		  flag = true;

	    vthread_reap(tmp);
      }

      while (!thr->owned_contexts.empty())
	    vthread_release_context(thr);

      vthread_t parent = thr->parent;
      if (parent && parent->i_am_joining) {
	      // If a parent is waiting in a %join, wake it up. Note
	      // that it is possible to be waiting in a %join yet
	      // already scheduled if multiple child threads are
	      // ending. So check if the thread is already scheduled
	      // before scheduling it again.
	    parent->i_am_joining = 0;
	    if (! parent->i_have_ended)
		  schedule_vthread(parent, 0, true);

	    do_join(parent, thr);

      } else if (parent) {
	      /* If the parent is yet to %join me, let its %join
		 do the reaping. */
	      //assert(tmp->is_scheduled == 0);

      } else {
	      /* No parent at all. Goodbye. */
	    vthread_reap(thr);
      }

      return flag || (thr == match);
}

/*
 * Implement the %disable instruction by scanning the target scope for
 * all the target threads. Kill the target threads and wake up a
 * parent that is attempting a %join.
 */
bool of_DISABLE(vthread_t thr, vvp_code_t cp)
{
      __vpiScope*scope = static_cast<__vpiScope*>(cp->handle);

      bool disabled_myself_flag = false;

      while (! scope->threads.empty()) {
	    set<vthread_t>::iterator cur = scope->threads.begin();

	    if (do_disable(*cur, thr))
		  disabled_myself_flag = true;
      }

      return ! disabled_myself_flag;
}

/*
 * Similar to `of_DISABLE`. But will only disable a single thread of the
 * specified scope. The disabled thread will be the thread closest to the
 * current thread in thread hierarchy. This can either be the current thread,
 * either the thread itself or one of its parents.
 * This is used for SystemVerilog flow control instructions like `return`,
 * `continue` and `break`.
 */

bool of_DISABLE_FLOW(vthread_t thr, vvp_code_t cp)
{
      const __vpiScope*scope = static_cast<__vpiScope*>(cp->handle);
      vthread_t cur = thr;

      while (cur && cur->parent_scope != scope)
	    cur = cur->parent;

      assert(cur);
      if (cur)
	    return !do_disable(cur, thr);

      return false;
}

/*
 * Disable the detached children of the given thread and, before that,
 * the detached children of all its descendants. do_disable() only
 * follows the joined children, so without this a detached grandchild
 * would be fully detached when its parent is reaped and keep running.
 */
static void disable_detached_descendants(vthread_t thr, vthread_t match)
{
      for (set<vthread_t>::iterator cur = thr->children.begin()
		 ; cur != thr->children.end() ; ++cur)
	    disable_detached_descendants(*cur, match);

      while (! thr->detached_children.empty()) {
	    vthread_t child = *(thr->detached_children.begin());
	    assert(child);
	    assert(child->parent == thr);
	    disable_detached_descendants(child, match);
	      /* Disabling the children can never match the parent thread. */
	    bool res = do_disable(child, match);
	    assert(! res);
	    vthread_reap(child);
      }
}

/*
 * Implement the %disable/fork (SystemVerilog) instruction by disabling
 * all the detached descendants of the given thread.
 */
bool of_DISABLE_FORK(vthread_t thr, vvp_code_t)
{
	/* If a %disable/fork is being executed then the parent thread
	 * cannot be waiting in a join. */
      assert(! thr->i_am_joining);

	/* There should be no active children to disable. */
      assert(thr->children.empty());

	/* Disable any detached children and their descendants. */
      disable_detached_descendants(thr, thr);

      return true;
}

/*
 * %dispatch/virt <scope>
 *
 * This is the first instruction of a virtual function. Pop the handle
 * of the object that the function is called on and, if the class of the
 * object overrides the function, continue with the code of the
 * override. Otherwise continue with the next instruction.
 */
bool of_DISPATCH_VIRT(vthread_t thr, vvp_code_t cp)
{
      vvp_object_t obj;
      thr->pop_object(obj);

      if (const vvp_cobject*cobj = obj.peek<vvp_cobject>()) {
	    if (vvp_code_t code = cobj->get_virtual(cp->handle))
		  thr->pc = code;
      }

      return true;
}

/*
 * This function divides a 2-word number {high, a} by a 1-word
 * number. Assume that high < b.
 */
static unsigned long divide2words(unsigned long a, unsigned long b,
				  unsigned long high)
{
      unsigned long result = 0;
      while (high > 0) {
	    unsigned long tmp_result = ULONG_MAX / b;
	    unsigned long remain = ULONG_MAX % b;

	    remain += 1;
	    if (remain >= b) {
		  remain -= b;
		  tmp_result += 1;
	    }

	      // Now 0x1_0...0 = b*tmp_result + remain
	      // high*0x1_0...0 = high*(b*tmp_result + remain)
	      // high*0x1_0...0 = high*b*tmp_result + high*remain

	      // We know that high*0x1_0...0 >= high*b*tmp_result, and
	      // we know that high*0x1_0...0 > high*remain. Use
	      // high*remain as the remainder for another iteration,
	      // and add tmp_result*high into the current estimate of
	      // the result.
	    result += tmp_result * high;

	      // The new iteration starts with high*remain + a.
	    remain = multiply_with_carry(high, remain, high);
	    a += remain;
            if(a < remain)
              high += 1;

	      // Now result*b + {high,a} == the input {high,a}. It is
	      // possible that the new high >= 1. If so, it will
	      // certainly be less than high from the previous
	      // iteration. Do another iteration and it will shrink,
	      // eventually to 0.
      }

	// high is now 0, so a is the remaining remainder, so we can
	// finish off the integer divide with a simple a/b.

      return result + a/b;
}

static unsigned long* divide_bits(unsigned long*ap, const unsigned long*bp, unsigned wid)
{
	// Do all our work a cpu-word at a time. The "words" variable
	// is the number of words of the wid.
      unsigned words = (wid+CPU_WORD_BITS-1) / CPU_WORD_BITS;

      unsigned btop = words-1;
      while (btop > 0 && bp[btop] == 0)
	    btop -= 1;

	// Detect divide by 0, and exit.
      if (btop==0 && bp[0]==0)
	    return 0;

	// Normalize the operands: shift both left until the most
	// significant bit of the top divisor word is set. Only then
	// is a quotient word estimated from the top divisor word at
	// most 2 too large (Knuth, TAOCP Vol. 2, 4.3.1, Algorithm D).
	// Without this, a small top divisor word (e.g. 65'h1_ffff...)
	// gives a wildly large estimate and the correction loop below
	// effectively never ends. The shifted dividend needs one more
	// word than the input.
      unsigned shift = 0;
      while (((bp[btop] << shift) >> (CPU_WORD_BITS-1)) == 0)
	    shift += 1;

      unsigned long*an = new unsigned long[words+1];
      unsigned long*bn = new unsigned long[words+1];
      for (unsigned idx = 0 ; idx <= words ; idx += 1) {
	    unsigned long a_hi = idx < words ? ap[idx] : 0;
	    unsigned long b_hi = idx < words ? bp[idx] : 0;
	    if (shift == 0) {
		  an[idx] = a_hi;
		  bn[idx] = b_hi;
	    } else {
		  unsigned long a_lo = idx > 0 ? ap[idx-1] : 0;
		  unsigned long b_lo = idx > 0 ? bp[idx-1] : 0;
		  an[idx] = (a_hi << shift) | (a_lo >> (CPU_WORD_BITS-shift));
		  bn[idx] = (b_hi << shift) | (b_lo >> (CPU_WORD_BITS-shift));
	    }
      }

	// The result array will eventually accumulate the result. The
	// diff array is a difference that we use in the intermediate.
      unsigned long*diff  = new unsigned long[btop+2];
      unsigned long*result= new unsigned long[words];
      for (unsigned idx = 0 ; idx < words ; idx += 1)
	    result[idx] = 0;

      for (unsigned cur = words-btop ; cur > 0 ; cur -= 1) {
	    unsigned cur_ptr = cur-1;

	      // The partial remainder an[cur_ptr..] is less than
	      // bn<<(cur_ptr+1), so its top word is <= bn[btop].
	    unsigned long high = an[cur_ptr+btop+1];
	    unsigned long cur_res;
	    if (high >= bn[btop])
		  cur_res = ULONG_MAX;
	    else
		  cur_res = divide2words(an[cur_ptr+btop], bn[btop], high);

	    if (cur_res == 0)
		  continue;

	      // cur_res is a guesstimate of the result this far. It
	      // may be up to 2 too big. Try it, and if the difference
	      // comes out negative, then adjust.

	      // diff = bn * cur_res;
	    multiply_array_imm(diff, bn, btop+2, cur_res);
	      // an -= diff << cur_ptr
	    unsigned long carry = 1;
	    for (unsigned idx = 0 ; idx < btop+2 ; idx += 1)
		  an[cur_ptr+idx] = add_with_carry(an[cur_ptr+idx], ~diff[idx], carry);

	      // an has the diff subtracted out of it. If cur_res was
	      // too large, then an will turn negative. (We easily
	      // tell that an turned negative by looking at
	      // carry&1. If it is 0, then it is *negative*.) In that
	      // case, add bn back in and reduce cur_res.
	    if ((carry&1) == 0) {
		    // Keep adding b back in until the remainder
		    // becomes positive again.
		  do {
			cur_res -= 1;
			carry = 0;
			for (unsigned idx = 0 ; idx < btop+2 ; idx += 1)
			      an[cur_ptr+idx] = add_with_carry(an[cur_ptr+idx], bn[idx], carry);
		  } while (carry == 0);
	    }

	    result[cur_ptr] = cur_res;
      }

	// Undo the normalization to leave the remainder in ap. We
	// should find that:
	//  input-a = bp * result + ap;
      for (unsigned idx = 0 ; idx < words ; idx += 1) {
	    if (shift == 0)
		  ap[idx] = an[idx];
	    else
		  ap[idx] = (an[idx] >> shift) | (an[idx+1] << (CPU_WORD_BITS-shift));
      }

      delete[]an;
      delete[]bn;
      delete[]diff;
      return result;
}

/*
 * %div
 */
bool of_DIV(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valb = thr->pop_vec4();
      vvp_vector4_t vala = thr->pop_vec4();

      assert(vala.size()== valb.size());
      unsigned wid = vala.size();

      unsigned long*ap = vala.subarray(0, wid);
      if (ap == 0) {
	    vvp_vector4_t tmp(wid, BIT4_X);
	    thr->push_vec4(tmp);
	    return true;
      }

      unsigned long*bp = valb.subarray(0, wid);
      if (bp == 0) {
	    delete[]ap;
	    vvp_vector4_t tmp(wid, BIT4_X);
	    thr->push_vec4(tmp);
	    return true;
      }

	// If the value fits in a single CPU word, then do it the easy way.
      if (wid <= CPU_WORD_BITS) {
	    if (bp[0] == 0) {
		  vvp_vector4_t tmp(wid, BIT4_X);
		  thr->push_vec4(tmp);
	    } else {
		  ap[0] /= bp[0];
		  vala.setarray(0, wid, ap);
		  thr->push_vec4(vala);
	    }
	    delete[]ap;
	    delete[]bp;
	    return true;
      }

      unsigned long*result = divide_bits(ap, bp, wid);
      if (result == 0) {
	    delete[]ap;
	    delete[]bp;
	    vvp_vector4_t tmp(wid, BIT4_X);
	    thr->push_vec4(tmp);
	    return true;
      }

	// Now ap contains the remainder and result contains the
	// desired result. We should find that:
	//  input-a = bp * result + ap;

      vala.setarray(0, wid, result);
      thr->push_vec4(vala);
      delete[]ap;
      delete[]bp;
      delete[]result;

      return true;
}


static void negate_words(unsigned long*val, unsigned words)
{
      unsigned long carry = 1;
      for (unsigned idx = 0 ; idx < words ; idx += 1)
	    val[idx] = add_with_carry(0, ~val[idx], carry);
}

/*
 * %div/s
 */
bool of_DIV_S(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valb = thr->pop_vec4();
      vvp_vector4_t&vala = thr->peek_vec4();

      assert(vala.size()== valb.size());
      unsigned wid = vala.size();
      unsigned words = (wid + CPU_WORD_BITS - 1) / CPU_WORD_BITS;

	// Get the values, left in right, in binary form. If there is
	// a problem with either (caused by an X or Z bit) then we
	// know right away that the entire result is X.
      unsigned long*ap = vala.subarray(0, wid);
      if (ap == 0) {
	    vvp_vector4_t tmp(wid, BIT4_X);
	    vala = tmp;
	    return true;
      }

      unsigned long*bp = valb.subarray(0, wid);
      if (bp == 0) {
	    delete[]ap;
	    vvp_vector4_t tmp(wid, BIT4_X);
	    vala = tmp;
	    return true;
      }

	// Sign extend the bits in the array to fill out the array.
      unsigned long sign_mask = 0;
      if (unsigned long sign_bits = (words*CPU_WORD_BITS) - wid) {
	    sign_mask = -1UL << (CPU_WORD_BITS-sign_bits);
	    if (ap[words-1] & (sign_mask>>1))
		  ap[words-1] |= sign_mask;
	    if (bp[words-1] & (sign_mask>>1))
		  bp[words-1] |= sign_mask;
      }

	// If the value fits in a single word, then use the native divide.
      if (wid <= CPU_WORD_BITS) {
	    if (bp[0] == 0) {
		  vvp_vector4_t tmp(wid, BIT4_X);
		  vala = tmp;
	    } else if (((long)ap[0] == LONG_MIN) && ((long)bp[0] == -1)) {
		  vvp_vector4_t tmp(wid, BIT4_0);
		  tmp.set_bit(wid-1, BIT4_1);
		  vala = tmp;
	    } else {
		  long tmpa = (long) ap[0];
		  long tmpb = (long) bp[0];
		  long res = tmpa / tmpb;
		  ap[0] = ((unsigned long)res) & ~sign_mask;
		  vala.setarray(0, wid, ap);
	    }
	    delete[]ap;
	    delete[]bp;
	    return true;
      }

	// We need to the actual division to positive integers. Make
	// them positive here, and remember the negations.
      bool negate_flag = false;
      if ( ((long) ap[words-1]) < 0 ) {
	    negate_flag = true;
	    negate_words(ap, words);
      }
      if ( ((long) bp[words-1]) < 0 ) {
	    negate_flag ^= true;
	    negate_words(bp, words);
      }

      unsigned long*result = divide_bits(ap, bp, wid);
      if (result == 0) {
	    delete[]ap;
	    delete[]bp;
	    vvp_vector4_t tmp(wid, BIT4_X);
	    vala = tmp;
	    return true;
      }

      if (negate_flag) {
	    negate_words(result, words);
      }

      result[words-1] &= ~sign_mask;

      vala.setarray(0, wid, result);
      delete[]ap;
      delete[]bp;
      delete[]result;
      return true;
}

bool of_DIV_WR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();
      thr->push_real(l / r);

      return true;
}

/*
 * %dup/obj
 * %dup/real
 * %dup/vec4
 *
 * Push a duplicate of the object on the appropriate stack.
 */
bool of_DUP_OBJ(vthread_t thr, vvp_code_t)
{
      vvp_object_t src = thr->peek_object();

        // If it is null push a new null object
      if (src.test_nil())
	    thr->push_object(vvp_object_t());
      else
	    thr->push_object(src.duplicate());

      return true;
}

bool of_DUP_REAL(vthread_t thr, vvp_code_t)
{
      thr->push_real(thr->peek_real(0));
      return true;
}

bool of_DUP_STR(vthread_t thr, vvp_code_t)
{
      thr->push_str(thr->peek_str(0));
      return true;
}

bool of_DUP_VEC4(vthread_t thr, vvp_code_t)
{
      thr->push_vec4(thr->peek_vec4(0));
      return true;
}

/*
 * This terminates the current thread. If there is a parent who is
 * waiting for me to die, then I schedule it. At any rate, I mark
 * myself as a zombie by setting my pc to 0.
 */
bool of_END(vthread_t thr, vvp_code_t)
{
      assert(! thr->waiting_for_event);
      thr->i_have_ended = 1;
      thr->pc = codespace_null();

	/* Fully detach any detached children. */
      while (! thr->detached_children.empty()) {
	    vthread_t child = *(thr->detached_children.begin());
	    assert(child);
	    assert(child->parent == thr);
	    assert(child->i_am_detached);
	    child->parent = 0;
	    child->i_am_detached = 0;
	    thr->detached_children.erase(thr->detached_children.begin());
      }

	/* It is an error to still have active children running at this
	 * point in time. They should have all been detached or joined. */
      assert(thr->children.empty());

	/* If I have a parent who is waiting for me, then mark that I
	   have ended, and schedule that parent. Also, finish the
	   %join for the parent. */
      if (!thr->i_am_detached && thr->parent && thr->parent->i_am_joining) {
	    vthread_t tmp = thr->parent;
	    assert(! thr->i_am_detached);

	    tmp->i_am_joining = 0;
	    schedule_vthread(tmp, 0, true);
	    do_join(tmp, thr);
	    return false;
      }

	/* If this thread is not fully detached then remove it from the
	 * parents detached_children set and reap it. */
      if (thr->i_am_detached) {
	    vthread_t tmp = thr->parent;
	    assert(tmp);
	    size_t res = tmp->detached_children.erase(thr);
	    assert(res == 1);
	      /* If the parent is waiting for the detached children to
	       * finish then the last detached child needs to tell the
	       * parent to wake up when it is finished. */
	    if (tmp->i_am_waiting && tmp->detached_children.empty()) {
		  tmp->i_am_waiting = 0;
		  schedule_vthread(tmp, 0, true);
	    }
	      /* Fully detach this thread so it will be reaped below. */
	    thr->i_am_detached = 0;
	    thr->parent = 0;
      }

	/* If I have no parent, then no one can %join me and there is
	 * no reason to stick around. This can happen, for example if
	 * I am an ``initial'' thread. */
      if (thr->parent == 0) {
	    vthread_reap(thr);
	    return false;
      }

	/* If I make it this far, then I have a parent who may wish
	   to %join me. Remain a zombie so that it can. */

      return false;
}

/*
 * %event <var-label>
 */
bool of_EVENT(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr (cp->net, 0);
      vvp_vector4_t tmp (1, BIT4_X);
      vvp_send_vec4(ptr, tmp, thr->wt_context);
      return true;
}

/*
 * %event/nb <var-label>, <delay>
 */
bool of_EVENT_NB(vthread_t thr, vvp_code_t cp)
{
      vvp_time64_t delay;

      delay = thr->words[cp->bit_idx[0]].w_uint;
      schedule_propagate_event(cp->net, delay);
      return true;
}

/*
 * %event/obj <pid>
 *
 * Pop a class object from the object stack and trigger the event that
 * is its property <pid>.
 */
bool of_EVENT_OBJ(vthread_t thr, vvp_code_t cp)
{
      vvp_object_t obj;
      thr->pop_object(obj);

      vvp_cobject*cobj = obj.peek<vvp_cobject>();
      if (cobj == 0) {
	    cerr << thr->get_fileline()
	         << "Error: event triggered through a null object handle."
	         << endl;
	    return true;
      }

      vvp_object_t val;
      cobj->get_object(cp->number, val, 0);
      val.peek<vvp_event_object>()->trigger();

      return true;
}

bool of_EVCTL(vthread_t thr, vvp_code_t cp)
{
      assert(thr->event == 0 && thr->ecount == 0);
      thr->event = cp->wait;
      thr->ecount = thr->words[cp->bit_idx[0]].w_uint;
      return true;
}
bool of_EVCTLC(vthread_t thr, vvp_code_t)
{
      thr->event = 0;
      thr->ecount = 0;
      return true;
}

bool of_EVCTLI(vthread_t thr, vvp_code_t cp)
{
      assert(thr->event == 0 && thr->ecount == 0);
      thr->event = cp->wait;
      thr->ecount = cp->bit_idx[0];
      return true;
}

bool of_EVCTLS(vthread_t thr, vvp_code_t cp)
{
      assert(thr->event == 0 && thr->ecount == 0);
      thr->event = cp->wait;
      int64_t val = thr->words[cp->bit_idx[0]].w_int;
      if (val < 0) val = 0;
      thr->ecount = val;
      return true;
}

bool of_FLAG_GET_VEC4(vthread_t thr, vvp_code_t cp)
{
      int flag = cp->number;
      assert(flag < vthread_s::FLAGS_COUNT);

      vvp_vector4_t val (1, thr->flags[flag]);
      thr->push_vec4(val);

      return true;
}

/*
 * %flag_inv <flag1>
 */
bool of_FLAG_INV(vthread_t thr, vvp_code_t cp)
{
      int flag1 = cp->bit_idx[0];

      thr->flags[flag1] = ~ thr->flags[flag1];
      return true;
}

/*
 * %flag_mov <flag1>, <flag2>
 */
bool of_FLAG_MOV(vthread_t thr, vvp_code_t cp)
{
      int flag1 = cp->bit_idx[0];
      int flag2 = cp->bit_idx[1];

      thr->flags[flag1] = thr->flags[flag2];
      return true;
}

/*
 * %flag_or <flag1>, <flag2>
 */
bool of_FLAG_OR(vthread_t thr, vvp_code_t cp)
{
      int flag1 = cp->bit_idx[0];
      int flag2 = cp->bit_idx[1];

      thr->flags[flag1] = thr->flags[flag1] | thr->flags[flag2];
      return true;
}

bool of_FLAG_SET_IMM(vthread_t thr, vvp_code_t cp)
{
      int flag = cp->number;
      int vali = cp->bit_idx[0];

      assert(flag < vthread_s::FLAGS_COUNT);
      assert(vali >= 0 && vali < 4);

      static const vvp_bit4_t map_bit[4] = {BIT4_0, BIT4_1, BIT4_Z, BIT4_X};
      thr->flags[flag] = map_bit[vali];
      return true;
}

bool of_FLAG_SET_VEC4(vthread_t thr, vvp_code_t cp)
{
      int flag = cp->number;
      assert(flag < vthread_s::FLAGS_COUNT);

      const vvp_vector4_t&val = thr->peek_vec4();
      thr->flags[flag] = val.value(0);
      thr->pop_vec4(1);

      return true;
}

/*
 * the %force/link instruction connects a source node to a
 * destination node. The destination node must be a signal, as it is
 * marked with the source of the force so that it may later be
 * unlinked without specifically knowing the source that this
 * instruction used.
 */
bool of_FORCE_LINK(vthread_t, vvp_code_t cp)
{
      vvp_net_t*dst = cp->net;
      vvp_net_t*src = cp->net2;

      assert(dst->fil);
      dst->fil->force_link(dst, src);

      return true;
}

/*
 * The %force/vec4 instruction invokes a force assign of a constant value
 * to a signal. The instruction arguments are:
 *
 *     %force/vec4 <net> ;
 *
 * where the <net> is the net label assembled into a vvp_net pointer,
 * and the value to be forced is popped from the vec4 stack.\.
 *
 * The instruction writes a vvp_vector4_t value to port-2 of the
 * target signal.
 */
bool of_FORCE_VEC4(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      vvp_vector4_t value = thr->pop_vec4();

	/* Send the force value to the filter on the node. */

      assert(net->fil);
      if (value.size() != net->fil->filter_size())
	    value = coerce_to_width(value, net->fil->filter_size());

      net->force_vec4(value, vvp_vector2_t(vvp_vector2_t::FILL1, net->fil->filter_size()));

      return true;
}

/*
 * %force/vec4/off <net>, <off>
 */
bool of_FORCE_VEC4_OFF(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      unsigned base_idx = cp->bit_idx[0];
      int64_t base = base_idx ? thr->words[base_idx].w_int : 0;
      vvp_vector4_t value = thr->pop_vec4();

      assert(net->fil);

      if (base_idx != 0 && thr->flags[4] == BIT4_1) {
	    return true;
      }

	// This is the width of the target vector.
      unsigned use_size = net->fil->filter_size();

      if (!resize_rval_vec(value, base, use_size)) return true;
      unsigned wid = value.size();

	// Make a mask of which bits are to be forced, 0 for unforced
	// bits and 1 for forced bits.
      vvp_vector2_t mask (vvp_vector2_t::FILL0, use_size);
      for (unsigned idx = 0 ; idx < wid ; idx += 1)
	    mask.set_bit(base+idx, 1);

      vvp_vector4_t tmp (use_size, BIT4_Z);

	// vvp_net_t::force_vec4 propagates all the bits of the
	// forced vector value, regardless of the mask. This
	// ensures the unforced bits retain their current value.
      vvp_signal_value*sig = dynamic_cast<vvp_signal_value*>(net->fil);
      assert(sig);
      sig->vec4_value(tmp);

      tmp.set_vec(base, value);

      net->force_vec4(tmp, mask);
      return true;
}

/*
 * %force/vec4/off/d <net>, <off>, <del>
 */
bool of_FORCE_VEC4_OFF_D(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      unsigned base_idx = cp->bit_idx[0];
      long base = base_idx ? thr->words[base_idx].w_int : 0;

      unsigned delay_idx = cp->bit_idx[1];
      vvp_time64_t delay = thr->words[delay_idx].w_uint;

      vvp_vector4_t value = thr->pop_vec4();

      assert(net->fil);

      if (base_idx != 0 && thr->flags[4] == BIT4_1) {
	    return true;
      }

	// This is the width of the target vector.
      unsigned use_size = net->fil->filter_size();

      if (base >= (long)use_size)
	    return true;
      if (base < -(long)use_size)
	    return true;

      schedule_force_vector(net, base, use_size, value, delay);
      return true;
}

bool of_FORCE_WR(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net  = cp->net;
      double value = thr->pop_real();

      net->force_real(value, vvp_vector2_t(vvp_vector2_t::FILL1, 1));

      return true;
}

/*
 * The %fork instruction causes a new child to be created and pushed
 * in front of any existing child. This causes the new child to be
 * added to the list of children, and for me to be the parent of the
 * new child.
 */
static bool do_fork(vthread_t thr, vvp_code_t cp, bool parallel)
{
      vthread_t child = vthread_new(cp->cptr2, cp->scope);
      if (parallel)
	    child->if_report_generation.reset();

      if (cp->scope->is_automatic()) {
              /* The context allocated for this child is the top entry
                 on the write context stack. */
            child->wt_context = thr->wt_context;
            child->rd_context = thr->wt_context;
      }

      child->parent = thr;
      thr->children.insert(child);

      if (thr->i_am_in_function) {
	    child->is_scheduled = 1;
	    child->i_am_in_function = 1;
	      // A nested flow exit may reap this thread before the call returns.
	    bool delay_delete = thr->delay_delete;
	    thr->delay_delete = 1;
	    vthread_run(child);
	    running_thread = thr;
	    if (thr->i_was_disabled) return false;
	    thr->delay_delete = delay_delete;
      } else {
	    schedule_vthread(child, 0, true);
      }
      return true;
}

bool of_FORK(vthread_t thr, vvp_code_t cp)
{
      return do_fork(thr, cp, false);
}

bool of_FORK_PARALLEL(vthread_t thr, vvp_code_t cp)
{
      return do_fork(thr, cp, true);
}

bool of_FREE(vthread_t thr, vvp_code_t cp)
{
      assert(!thr->owned_contexts.empty());
      assert(thr->owned_contexts.back().first == cp->scope);
      assert(thr->owned_contexts.back().second == thr->rd_context);
      vthread_release_context(thr);

      return true;
}

class if_report_event : public vvp_gen_event_s {
    public:
      if_report_event(vthread_t thr, vvp_code_t cp, unsigned mode, bool overlap)
      : generation_(thr->if_report_generation), expected_(*generation_),
	file_(file_names.at(cp->bit_idx[0])), line_(cp->bit_idx[1]),
	scope_(thr->parent_scope->vpi_get_str(vpiFullName)), mode_(mode),
	overlap_(overlap) { }

      void run_run() override
      {
	    if (*generation_ != expected_) return;
	    const char*quality = mode_ == 2 ? "priority" : mode_ == 1 ? "unique0" : "unique";
	    vpi_mcd_printf(1, "WARNING: %s:%u: %s in %s if statement\n"
			  "         Time: %llu  Scope: %s\n",
			  file_.c_str(), line_,
			  overlap_ ? "multiple conditions matched" : "no condition matched",
			  quality, (unsigned long long)schedule_simtime(), scope_.c_str());
      }

    private:
      std::shared_ptr<unsigned long> generation_;
      unsigned long expected_;
      string file_;
      unsigned line_;
      string scope_;
      unsigned mode_;
      bool overlap_;
};

static void schedule_if_report(vthread_t thr, vvp_code_t cp,
			       unsigned mode, bool overlap)
{
      if (!thr->if_report_generation)
	    thr->if_report_generation = std::make_shared<unsigned long>(0);
      schedule_observed(new if_report_event(thr, cp, mode, overlap));
}

bool of_IF_CHECK(vthread_t thr, vvp_code_t cp)
{
      unsigned long count = cp->number / 8;
      unsigned mode = cp->number % 8;
      unsigned long first = count, matches = 0;
      for (unsigned long idx = 0; idx < count; idx += 1) {
	    if (thr->peek_vec4(count - idx - 1).value(0) == BIT4_1) {
		  if (matches == 0) first = idx;
		  matches += 1;
	    }
      }
      thr->pop_vec4(count);
      for (unsigned long idx = count; idx > 0; idx -= 1)
	    thr->push_vec4(vvp_vector4_t(1, idx - 1 == first ? BIT4_1 : BIT4_0));

      if (matches > 1)
	    schedule_if_report(thr, cp, mode & 1, true);
      else if (matches == 0 && !(mode & 5))
	    schedule_if_report(thr, cp, 0, false);
      return true;
}

bool of_IF_REPORT(vthread_t thr, vvp_code_t cp)
{
      schedule_if_report(thr, cp, cp->number, false);
      return true;
}

bool of_GETC(vthread_t thr, vvp_code_t cp)
{
      int32_t idx = thr->words[cp->bit_idx[0]].w_int;
      const string str = thr->pop_str();
      int8_t byte = 0;

      if (idx >= 0 && idx < (int32_t)str.size() &&
          (thr->flags[4] == BIT4_0)) {
	    byte = str[idx];
      }

      thr->push_vec4(vvp_vector4_t(8, byte));

      return true;
}

/*
 * %inv
 *
 * Logically, this pops a value, inverts is (Verilog style, with Z and
 * X converted to X) and pushes the result. We can more efficiently
 * just to the invert in place.
 */
bool of_INV(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t&val = thr->peek_vec4();
      val.invert();
      return true;
}


/*
 * Index registers, arithmetic.
 */

static inline int64_t get_as_64_bit(uint32_t low_32, uint32_t high_32)
{
      int64_t low = low_32;
      int64_t res = high_32;

      res <<= 32;
      res |= low;
      return res;
}

bool of_IX_ADD(vthread_t thr, vvp_code_t cp)
{
      thr->words[cp->number].w_int += get_as_64_bit(cp->bit_idx[0],
                                                    cp->bit_idx[1]);
      return true;
}

bool of_IX_SUB(vthread_t thr, vvp_code_t cp)
{
      thr->words[cp->number].w_int -= get_as_64_bit(cp->bit_idx[0],
                                                    cp->bit_idx[1]);
      return true;
}

bool of_IX_MUL(vthread_t thr, vvp_code_t cp)
{
      thr->words[cp->number].w_int *= get_as_64_bit(cp->bit_idx[0],
                                                    cp->bit_idx[1]);
      return true;
}

bool of_IX_LOAD(vthread_t thr, vvp_code_t cp)
{
      thr->words[cp->number].w_int = get_as_64_bit(cp->bit_idx[0],
                                                   cp->bit_idx[1]);
      return true;
}

bool of_IX_MOV(vthread_t thr, vvp_code_t cp)
{
      thr->words[cp->bit_idx[0]].w_int = thr->words[cp->bit_idx[1]].w_int;
      return true;
}

bool of_IX_GETV(vthread_t thr, vvp_code_t cp)
{
      unsigned index = cp->bit_idx[0];
      vvp_signal_value*sig = cp->sig_val;
      assert(sig);

      vvp_vector4_t vec;
      sig->vec4_value(vec);
      bool overflow_flag;
      uint64_t val = 0;
      bool known_flag = vector4_to_value(vec, overflow_flag, val);

      if (known_flag)
	    thr->words[index].w_uint = val;
      else
	    thr->words[index].w_uint = 0;

	/* Set bit 4 as a flag if the input is unknown. */
      thr->flags[4] = known_flag ? (overflow_flag ? BIT4_X : BIT4_0) : BIT4_1;

      return true;
}

bool of_IX_GETV_S(vthread_t thr, vvp_code_t cp)
{
      unsigned index = cp->bit_idx[0];
      vvp_signal_value*sig = cp->sig_val;
      assert(sig);

      vvp_vector4_t vec;
      sig->vec4_value(vec);
      int64_t val;
      bool known_flag = vector4_to_value(vec, val, true, true);

      if (known_flag)
	    thr->words[index].w_int = val;
      else
	    thr->words[index].w_int = 0;

	/* Set bit 4 as a flag if the input is unknown. */
      thr->flags[4] = known_flag? BIT4_0 : BIT4_1;

      return true;
}

static uint64_t vec4_to_index(vthread_t thr, bool signed_flag)
{
	// Get all the information we need about the vec4 vector, then
	// pop it away. We only need the bool bits and the length.
      const vvp_vector4_t&val = thr->peek_vec4();
      unsigned val_size = val.size();
      unsigned long*bits = val.subarray(0, val_size, false);
      thr->pop_vec4(1);

	// If there are X/Z bits, then the subarray will give us a nil
	// pointer. Set a flag to indicate the error, and give up.
      if (bits == 0) {
	    thr->flags[4] = BIT4_1;
	    return 0;
      }

      uint64_t v = 0;
      thr->flags[4] = BIT4_0;

      assert(sizeof(bits[0]) <= sizeof(v));

      v = 0;
      for (unsigned idx = 0 ; idx < val_size ; idx += 8*sizeof(bits[0])) {
	    uint64_t tmp = bits[idx/8/sizeof(bits[0])];
	    if (idx < 8*sizeof(v)) {
		  v |= tmp << idx;
	    } else {
		  bool overflow = signed_flag && (v >> 63) ? ~tmp != 0 : tmp != 0;
		  if (overflow) {
			thr->flags[4] = BIT4_X;
			break;
		  }
	    }
      }

	// Set the high bits that are not necessarily filled in by the
	// subarray function.
      if (val_size < 8*sizeof(v)) {
	    if (signed_flag && (v & (static_cast<uint64_t>(1)<<(val_size-1)))) {
		    // Propagate the sign bit...
		  v |= (~static_cast<uint64_t>(0)) << val_size;

	    } else {
		    // Fill with zeros.
		  v &= ~((~static_cast<uint64_t>(0)) << val_size);
	    }

      }

      delete[]bits;
      return v;
}

/*
 * %ix/vec4 <idx>
 */
bool of_IX_VEC4(vthread_t thr, vvp_code_t cp)
{
      unsigned use_idx = cp->number;
      thr->words[use_idx].w_uint = vec4_to_index(thr, false);
      return true;
}

/*
 * %ix/vec4/s <idx>
 */
bool of_IX_VEC4_S(vthread_t thr, vvp_code_t cp)
{
      unsigned use_idx = cp->number;
      thr->words[use_idx].w_uint = vec4_to_index(thr, true);
      return true;
}

/*
 * The various JMP instruction work simply by pulling the new program
 * counter from the instruction and resuming. If the jump is
 * conditional, then test the bit for the expected value first.
 */
bool of_JMP(vthread_t thr, vvp_code_t cp)
{
      thr->pc = cp->cptr;

	/* Normally, this returns true so that the processor just
	   keeps going to the next instruction. However, if there was
	   a $stop or vpiStop, returning false here can break the
	   simulation out of a hung loop. */
      if (schedule_stopped()) {
	    schedule_vthread(thr, 0, false);
	    return false;
      }

      return true;
}

bool of_JMP_FLOW(vthread_t thr, vvp_code_t cp)
{
      vthread_t child = thr;
      while (child->parent && child->parent->parent_scope != cp->scope)
	    child = child->parent;
      vthread_t target = child->parent;
      assert(target && target->parent_scope == cp->scope);

      const bool joining = target->i_am_joining;
      const bool release = target->wt_context != target->rd_context;
      target->pc = cp->cptr2;
      do_disable(child, thr);
      if (!joining)
	    do_join(target, child);
      if (release)
	    vthread_release_context(target);
      return false;
}

/*
 * %jmp/0 <pc>, <flag>
 */
bool of_JMP0(vthread_t thr, vvp_code_t cp)
{
      if (thr->flags[cp->bit_idx[0]] == BIT4_0)
	    thr->pc = cp->cptr;

	/* Normally, this returns true so that the processor just
	   keeps going to the next instruction. However, if there was
	   a $stop or vpiStop, returning false here can break the
	   simulation out of a hung loop. */
      if (schedule_stopped()) {
	    schedule_vthread(thr, 0, false);
	    return false;
      }

      return true;
}

/*
 * %jmp/0xz <pc>, <flag>
 */
bool of_JMP0XZ(vthread_t thr, vvp_code_t cp)
{
      if (thr->flags[cp->bit_idx[0]] != BIT4_1)
	    thr->pc = cp->cptr;

	/* Normally, this returns true so that the processor just
	   keeps going to the next instruction. However, if there was
	   a $stop or vpiStop, returning false here can break the
	   simulation out of a hung loop. */
      if (schedule_stopped()) {
	    schedule_vthread(thr, 0, false);
	    return false;
      }

      return true;
}

/*
 * %jmp/1 <pc>, <flag>
 */
bool of_JMP1(vthread_t thr, vvp_code_t cp)
{
      if (thr->flags[cp->bit_idx[0]] == BIT4_1)
	    thr->pc = cp->cptr;

	/* Normally, this returns true so that the processor just
	   keeps going to the next instruction. However, if there was
	   a $stop or vpiStop, returning false here can break the
	   simulation out of a hung loop. */
      if (schedule_stopped()) {
	    schedule_vthread(thr, 0, false);
	    return false;
      }

      return true;
}

/*
 * %jmp/1xz <pc>, <flag>
 */
bool of_JMP1XZ(vthread_t thr, vvp_code_t cp)
{
      if (thr->flags[cp->bit_idx[0]] != BIT4_0)
	    thr->pc = cp->cptr;

	/* Normally, this returns true so that the processor just
	   keeps going to the next instruction. However, if there was
	   a $stop or vpiStop, returning false here can break the
	   simulation out of a hung loop. */
      if (schedule_stopped()) {
	    schedule_vthread(thr, 0, false);
	    return false;
      }

      return true;
}

/*
 * The %join instruction causes the thread to wait for one child
 * to die.  If a child is already dead (and a zombie) then I reap
 * it and go on. Otherwise, I mark myself as waiting in a join so that
 * children know to wake me when they finish.
 */

static void do_join(vthread_t thr, vthread_t child)
{
      assert(child->parent == thr);

        /* If the immediate child thread is in an automatic scope... */
      if (child->wt_context) {
              /* and is the top level task/function thread... */
            if (thr->wt_context != thr->rd_context) {
                    /* Pop the child context from the write context stack. */
                  vvp_context_t child_context = thr->wt_context;
                  thr->wt_context = vvp_get_stacked_context(child_context);

                    /* Push the child context onto the read context stack */
                  vvp_set_stacked_context(child_context, thr->rd_context);
                  thr->rd_context = child_context;
            }
      }

      vthread_reap(child);
}

static bool do_join_opcode(vthread_t thr)
{
      assert( !thr->i_am_joining );
      assert( !thr->children.empty());

	// Are there any children that have already ended? If so, then
	// join with that one.
      for (set<vthread_t>::iterator cur = thr->children.begin()
		 ; cur != thr->children.end() ; ++cur) {
	    vthread_t curp = *cur;
	    if (! curp->i_have_ended)
		  continue;

	      // found something!
	    do_join(thr, curp);
	    return true;
      }

	// Otherwise, tell my children to awaken me when they end,
	// then pause.
      thr->i_am_joining = 1;
      return false;
}

bool of_JOIN(vthread_t thr, vvp_code_t)
{
      return do_join_opcode(thr);
}

/*
 * This %join/detach <n> instruction causes the thread to detach
 * threads that were created by an earlier %fork.
 */
bool of_JOIN_DETACH(vthread_t thr, vvp_code_t cp)
{
      unsigned long count = cp->number;

      assert(count == thr->children.size());

      while (! thr->children.empty()) {
	    vthread_t child = *thr->children.begin();
	    assert(child->parent == thr);

	    if (child->i_have_ended) {
		    // If the child has already ended, then reap it.
		  vthread_reap(child);

	    } else {
		  size_t res = child->parent->children.erase(child);
		  assert(res == 1);
		  child->i_am_detached = 1;
		  thr->detached_children.insert(child);
		    // A child in an automatic scope shares the context
		    // of this thread, and may outlive it.
		  if (child->wt_context && child->wt_context == thr->wt_context)
			vthread_hold_context(child, child->wt_context);
	    }
      }

      return true;
}

/*
 * %load/ar <array-label>, <index>;
*/
bool of_LOAD_AR(vthread_t thr, vvp_code_t cp)
{
      unsigned idx = cp->bit_idx[0];
      double word;

	/* The result is 0.0 if the address is undefined. */
      if (thr->flags[4] == BIT4_1) {
	    word = 0.0;
      } else {
	    unsigned adr = thr->words[idx].w_int;
	    word = cp->array->get_word_r(adr);
      }

      thr->push_real(word);
      return true;
}

template <typename ELEM>
static bool load_dar(vthread_t thr, vvp_code_t cp)
{
      int64_t adr = thr->words[3].w_int;
      vvp_net_t*net = cp->net;
      assert(net);

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*> (net->fun);
      assert(obj);

      vvp_darray*darray = obj->get_object().peek<vvp_darray>();

      ELEM word;
      if (darray &&
          (adr >= 0) && (thr->flags[4] == BIT4_0)) // A defined address >= 0
	    darray->get_word(adr, word);
      else
	    dq_default(word, obj->size());

      vthread_push(thr, word);
      return true;
}

/*
 * %load/dar/r <array-label>;
 */
bool of_LOAD_DAR_R(vthread_t thr, vvp_code_t cp)
{
      return load_dar<double>(thr, cp);
}

/*
 * %load/dar/str <array-label>;
 */
bool of_LOAD_DAR_STR(vthread_t thr, vvp_code_t cp)
{
      return load_dar<string>(thr, cp);
}

/*
 * %load/dar/obj <array-label>;
 */
bool of_LOAD_DAR_OBJ(vthread_t thr, vvp_code_t cp)
{
      return load_dar<vvp_object_t>(thr, cp);
}

/*
 * %load/dar/vec4 <array-label>;
 */
bool of_LOAD_DAR_VEC4(vthread_t thr, vvp_code_t cp)
{
      return load_dar<vvp_vector4_t>(thr, cp);
}

template <typename ELEM>
static bool load_prop_dar(vthread_t thr, vvp_code_t cp, unsigned wid)
{
      size_t pid = cp->number;
      int64_t adr = thr->words[3].w_int;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t pobj;
      cobj->get_object(pid, pobj, 0);
      vvp_darray*darray = pobj.peek<vvp_darray>();

      ELEM word;
      if (darray && (adr >= 0) && (thr->flags[4] == BIT4_0))
	    darray->get_word(adr, word);
      else
	    dq_default(word, wid);

      vthread_push(thr, word);
      return true;
}

/*
 * %load/prop/dar/r <pid>
 * %load/prop/dar/str <pid>
 * %load/prop/dar/vec4 <pid>, <wid>;
 *   Indexed read of queue/dynamic-array class property; object on stack,
 *   index in words[3] (same as %load/dar/vec4).
 */
bool of_LOAD_PROP_DAR_R(vthread_t thr, vvp_code_t cp)
{
      return load_prop_dar<double>(thr, cp, 0);
}

bool of_LOAD_PROP_DAR_STR(vthread_t thr, vvp_code_t cp)
{
      return load_prop_dar<string>(thr, cp, 0);
}

bool of_LOAD_PROP_DAR_VEC4(vthread_t thr, vvp_code_t cp)
{
      return load_prop_dar<vvp_vector4_t>(thr, cp, cp->bit_idx[0]);
}

/*
 * %load/obj <var-label>
 */
bool of_LOAD_OBJ(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      vvp_fun_signal_object*fun = dynamic_cast<vvp_fun_signal_object*> (net->fun);
      assert(fun);

      vvp_object_t val = fun->get_object();
      thr->push_object(val);

      return true;
}

/*
 * %load/obja <index>
 *    Loads the object from array, using index <index> as the index
 *    value. If flags[4] == 1, the calculation of <index> may have
 *    failed, so push nil.
 */
bool of_LOAD_OBJA(vthread_t thr, vvp_code_t cp)
{
      unsigned idx = cp->bit_idx[0];
      vvp_object_t word;

	/* The result is 0.0 if the address is undefined. */
      if (thr->flags[4] == BIT4_1) {
	    ; // Return nil
      } else {
	    unsigned adr = thr->words[idx].w_int;
	    cp->array->get_word_obj(adr, word);
      }

      thr->push_object(word);
      return true;
}

/*
 * %load/real <var-label>
 */
bool of_LOAD_REAL(vthread_t thr, vvp_code_t cp)
{
      __vpiHandle*tmp = cp->handle;
      t_vpi_value val;

      val.format = vpiRealVal;
      vpi_get_value(tmp, &val);

      thr->push_real(val.value.real);

      return true;
}

/*
 * %load/str <var-label>
 */
bool of_LOAD_STR(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;


      vvp_fun_signal_string*fun = dynamic_cast<vvp_fun_signal_string*> (net->fun);
      assert(fun);

      const string&val = fun->get_string();
      thr->push_str(val);

      return true;
}

bool of_LOAD_STRA(vthread_t thr, vvp_code_t cp)
{
      unsigned idx = cp->bit_idx[0];
      string word;

      if (thr->flags[4] == BIT4_1) {
	    word = "";
      } else {
	    unsigned adr = thr->words[idx].w_int;
	    word = cp->array->get_word_str(adr);
      }

      thr->push_str(word);
      return true;
}


/*
 * %load/vec4 <net>
 */
bool of_LOAD_VEC4(vthread_t thr, vvp_code_t cp)
{
	// Push a placeholder onto the stack in order to reserve the
	// stack space. Use a reference for the stack top as a target
	// for the load.
      thr->push_vec4(vvp_vector4_t());
      vvp_vector4_t&sig_value = thr->peek_vec4();

	// Extract the value from the signal directly into the
	// target stack position.
      vvp_signal_value*sig = cp->sig_val;
      assert(sig);
      sig->vec4_value(sig_value);

      return true;
}

/*
 * %load/vec4a <arr>, <adrx>
 */
bool of_LOAD_VEC4A(vthread_t thr, vvp_code_t cp)
{
      int adr_index = cp->bit_idx[0];

      long adr = thr->words[adr_index].w_int;

	// If flag[4] is set, then the calculation of the address
	// failed. Use an address outside the array, so that this load
	// returns the default value for the array: X for a 4-state
	// array or 0 for a 2-state array.
      if (thr->flags[4] == BIT4_1)
	    adr = cp->array->get_size();

      vvp_vector4_t tmp (cp->array->get_word(adr));
      thr->push_vec4(tmp);
      return true;
}

static void do_verylong_mod(vvp_vector4_t&vala, const vvp_vector4_t&valb,
			    bool left_is_neg, bool right_is_neg)
{
      bool out_is_neg = left_is_neg;
      const int len=vala.size();
      unsigned char *a, *z, *t;
      a = new unsigned char[len+1];
      z = new unsigned char[len+1];
      t = new unsigned char[len+1];

      unsigned char carry;
      unsigned char temp;

      int mxa = -1, mxz = -1;
      int i;
      int current, copylen;

      unsigned lb_carry = left_is_neg? 1 : 0;
      unsigned rb_carry = right_is_neg? 1 : 0;
      for (int idx = 0 ;  idx < len ;  idx += 1) {
	    unsigned lb = vala.value(idx);
	    unsigned rb = valb.value(idx);

	    if ((lb | rb) & 2) {
		  delete []t;
		  delete []z;
		  delete []a;
		  vvp_vector4_t tmp(len, BIT4_X);
		  vala = tmp;
		  return;
	    }

	    if (left_is_neg) {
		  lb = (1-lb) + lb_carry;
		  lb_carry = (lb & ~1)? 1 : 0;
		  lb &= 1;
	    }
	    if (right_is_neg) {
		  rb = (1-rb) + rb_carry;
		  rb_carry = (rb & ~1)? 1 : 0;
		  rb &= 1;
	    }

	    z[idx]=lb;
	    a[idx]=1-rb;	// for 2s complement add..
      }

      z[len]=0;
      a[len]=1;

      for(i=len-1;i>=0;i--) {
	    if(! a[i]) {
		  mxa=i;
		  break;
	    }
      }

      for(i=len-1;i>=0;i--) {
	    if(z[i]) {
		  mxz=i;
		  break;
	    }
      }

      if((mxa>mxz)||(mxa==-1)) {
	    if(mxa==-1) {
		  delete []t;
		  delete []z;
		  delete []a;
		  vvp_vector4_t tmpx (len, BIT4_X);
		  vala = tmpx;
		  return;
	    }

	    goto tally;
      }

      copylen = mxa + 2;
      current = mxz - mxa;

      while(current > -1) {
	    carry = 1;
	    for(i=0;i<copylen;i++) {
		  temp = z[i+current] + a[i] + carry;
		  t[i] = (temp&1);
		  carry = (temp>>1);
	    }

	    if(carry) {
		  for(i=0;i<copylen;i++) {
			z[i+current] = t[i];
		  }
	    }

	    current--;
      }

 tally:

      vvp_vector4_t tmp (len, BIT4_X);
      carry = out_is_neg? 1 : 0;
      for (int idx = 0 ;  idx < len ;  idx += 1) {
	    unsigned ob = z[idx];
	    if (out_is_neg) {
		  ob = (1-ob) + carry;
		  carry = (ob & ~1)? 1 : 0;
		  ob = ob & 1;
	    }
	    tmp.set_bit(idx, ob?BIT4_1:BIT4_0);
      }
      vala = tmp;
      delete []t;
      delete []z;
      delete []a;
}

bool of_MAX_WR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();
      if (r != r)
	    thr->push_real(l);
      else if (l != l)
	    thr->push_real(r);
      else if (r < l)
	    thr->push_real(l);
      else
	    thr->push_real(r);
      return true;
}

bool of_MIN_WR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();
      if (r != r)
	    thr->push_real(l);
      else if (l != l)
	    thr->push_real(r);
      else if (r < l)
	    thr->push_real(r);
      else
	    thr->push_real(l);
      return true;
}

bool of_MOD(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valb = thr->pop_vec4();
      vvp_vector4_t&vala = thr->peek_vec4();

      assert(vala.size()==valb.size());
      unsigned wid = vala.size();

      if(wid <= 8*sizeof(unsigned long long)) {
	    unsigned long long lv = 0, rv = 0;

	    for (unsigned idx = 0 ;  idx < wid ;  idx += 1) {
		  unsigned long long lb = vala.value(idx);
		  unsigned long long rb = valb.value(idx);

		  if ((lb | rb) & 2)
			goto x_out;

		  lv |= (unsigned long long) lb << idx;
		  rv |= (unsigned long long) rb << idx;
	    }

	    if (rv == 0)
		  goto x_out;

	    lv %= rv;

	    for (unsigned idx = 0 ;  idx < wid ;  idx += 1) {
		  vala.set_bit(idx, (lv&1)?BIT4_1 : BIT4_0);
		  lv >>= 1;
	    }

	    return true;

      } else {
	    do_verylong_mod(vala, valb, false, false);
	    return true;
      }

 x_out:
      vala = vvp_vector4_t(wid, BIT4_X);
      return true;
}

/*
 * %mod/s
 */
bool of_MOD_S(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valb = thr->pop_vec4();
      vvp_vector4_t&vala = thr->peek_vec4();

      assert(vala.size()==valb.size());
      unsigned wid = vala.size();

	/* Handle the case that we can fit the bits into a long-long
	   variable. We cause use native % to do the work. */
      if(wid <= 8*sizeof(long long)) {
	    long long lv = 0, rv = 0;

	    for (unsigned idx = 0 ;  idx < wid ;  idx += 1) {
		  long long lb = vala.value(idx);
		  long long rb = valb.value(idx);

		  if ((lb | rb) & 2)
			goto x_out;

		  lv |= (long long) lb << idx;
		  rv |= (long long) rb << idx;
	    }

	    if (rv == 0)
		  goto x_out;

	    if ((lv == LLONG_MIN) && (rv == -1))
		  goto zero_out;

	      /* Sign extend the signed operands when needed. */
	    if (wid < 8*sizeof(long long)) {
		  if (lv & (1LL << (wid-1)))
			lv |= -1ULL << wid;
		  if (rv & (1LL << (wid-1)))
			rv |= -1ULL << wid;
	    }

	    lv %= rv;

	    for (unsigned idx = 0 ;  idx < wid ;  idx += 1) {
		  vala.set_bit(idx, (lv&1)? BIT4_1 : BIT4_0);
		  lv >>= 1;
	    }

	      // vala is the top of the stack, edited in place, so we
	      // do not need to push the result.

	    return true;

      } else {

	    bool left_is_neg  = vala.value(vala.size()-1) == BIT4_1;
	    bool right_is_neg = valb.value(valb.size()-1) == BIT4_1;
	    do_verylong_mod(vala, valb, left_is_neg, right_is_neg);
	    return true;
      }

 x_out:
      vala = vvp_vector4_t(wid, BIT4_X);
      return true;
 zero_out:
      vala = vvp_vector4_t(wid, BIT4_0);
      return true;
}

/*
 * %mod/wr
 */
bool of_MOD_WR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();
      thr->push_real(fmod(l,r));

      return true;
}

/*
 * %neg/wr
 */
bool of_NEG_WR(vthread_t thr, vvp_code_t)
{
      thr->poke_real(0, -thr->peek_real(0));
      return true;
}

/*
 * %pad/s <wid>
 */
bool of_PAD_S(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      vvp_vector4_t&val = thr->peek_vec4();
      unsigned old_size = val.size();

	// Sign-extend.
      if (old_size < wid)
	    val.resize(wid, val.value(old_size-1));
      else
	    val.resize(wid);

      return true;
}

/*
 * %pad/u <wid>
 */
bool of_PAD_U(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      vvp_vector4_t&val = thr->peek_vec4();
      val.resize(wid, BIT4_0);

      return true;
}

/*
 * %part/s <wid>
 * %part/u <wid>
 * Two values are popped from the stack. First, pop the canonical
 * index of the part select, and second is the value to be
 * selected. The result is pushed back to the stack.
 */
static bool of_PART_base(vthread_t thr, vvp_code_t cp, bool signed_flag)
{
      unsigned wid = cp->number;

      vvp_vector4_t base4 = thr->pop_vec4();
      vvp_vector4_t&value = thr->peek_vec4();

      vvp_vector4_t res (wid, BIT4_X);

	// NOTE: This is treating the vector as signed. Is that correct?
      int32_t base;
      bool value_ok = vector4_to_value(base4, base, signed_flag);
      if (! value_ok) {
	    value = res;
	    return true;
      }

      if (base >= (int32_t)value.size()) {
	    value = res;
	    return true;
      }

      if ((base+(int)wid) <= 0) {
	    value = res;
	    return true;
      }

      long vbase = 0;
      if (base < 0) {
	    vbase = -base;
	    wid -= vbase;
	    base = 0;
      }

      if ((base+wid) > value.size()) {
	    wid = value.size() - base;
      }

      res .set_vec(vbase, value.subvalue(base, wid));
      value = res;

      return true;
}

bool of_PART_S(vthread_t thr, vvp_code_t cp)
{
      return of_PART_base(thr, cp, true);
}

bool of_PART_U(vthread_t thr, vvp_code_t cp)
{
      return of_PART_base(thr, cp, false);
}

/*
 * %parti/s <wid>, <basei>, <base_wid>
 * %parti/u <wid>, <basei>, <base_wid>
 *
 * Pop the value to be selected. The result is pushed back to the stack.
 */
static bool of_PARTI_base(vthread_t thr, vvp_code_t cp, bool signed_flag)
{
      unsigned wid = cp->number;
      uint32_t base = cp->bit_idx[0];
      uint32_t bwid = cp->bit_idx[1];

      vvp_vector4_t&value = thr->peek_vec4();

      vvp_vector4_t res (wid, BIT4_X);

	// NOTE: This is treating the vector as signed. Is that correct?
      int32_t use_base = base;
      if (signed_flag && bwid < 32 && (base&(1<<(bwid-1)))) {
	    use_base |= -1UL << bwid;
      }

      if (use_base >= (int32_t)value.size()) {
	    value = res;
	    return true;
      }

      if ((use_base+(int32_t)wid) <= 0) {
	    value = res;
	    return true;
      }

      long vbase = 0;
      if (use_base < 0) {
	    vbase = -use_base;
	    wid -= vbase;
	    use_base = 0;
      }

      if ((use_base+wid) > value.size()) {
	    wid = value.size() - use_base;
      }

      res .set_vec(vbase, value.subvalue(use_base, wid));
      value = res;

      return true;
}

bool of_PARTI_S(vthread_t thr, vvp_code_t cp)
{
      return of_PARTI_base(thr, cp, true);
}

bool of_PARTI_U(vthread_t thr, vvp_code_t cp)
{
      return of_PARTI_base(thr, cp, false);
}

/*
 * %mul
 */
bool of_MUL(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t r = thr->pop_vec4();
	// Rather then pop l, use it directly from the stack. When we
	// assign to 'l', that will edit the top of the stack, which
	// replaces a pop and a pull.
      vvp_vector4_t&l = thr->peek_vec4();

      l.mul(r);
      return true;
}

/*
 * %muli <vala>, <valb>, <wid>
 *
 * Pop1 operand, get the other operand from the arguments, and push
 * the result.
 */
bool of_MULI(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      vvp_vector4_t&l = thr->peek_vec4();

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t r (wid, BIT4_0);
      get_immediate_rval (cp, r);

      l.mul(r);
      return true;
}

bool of_MUL_WR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();
      thr->push_real(l * r);

      return true;
}

bool of_NAND(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valr = thr->pop_vec4();
      vvp_vector4_t&vall = thr->peek_vec4();
      assert(vall.size() == valr.size());

      vall &= valr;
      vall.invert();

      return true;
}

/*
 * %new/cobj <vpi_object>
 * This creates a new cobject (SystemVerilog class object) and pushes
 * it to the stack. The <vpi-object> is a __vpiHandle that is a
 * vpiClassDefn object that defines the item to be created.
 */
bool of_NEW_COBJ(vthread_t thr, vvp_code_t cp)
{
      const class_type*defn = dynamic_cast<const class_type*> (cp->handle);
      assert(defn);

      vvp_object_t tmp (new vvp_cobject(defn));
      thr->push_object(tmp);
      return true;
}

static vvp_object_t new_darray(const char*text, size_t size)
{
      vvp_object_t obj (vvp_darray::create(text, size));
      if (obj.test_nil()) {
	    cerr << get_fileline()
	         << "Internal error: Unsupported dynamic array type: "
	         << text << "." << endl;
	    assert(0);
      }

      return obj;
}

bool of_NEW_DARRAY(vthread_t thr, vvp_code_t cp)
{
      size_t size = thr->words[cp->bit_idx[0]].w_int;
      thr->push_object(new_darray(cp->text, size));
      return true;
}

template <typename ELEM>
static void copy_darray_words(vvp_darray*dst, vvp_darray*src, size_t size)
{
      for (size_t idx = 0 ; idx < size ; idx += 1) {
	    ELEM value;
	    src->get_word(idx, value);
	    dst->set_word(idx, value);
      }
}

/* Pop a queue or dynamic array from the object stack and push a new dynamic
   array of the given %new/darray type with a copy of its elements. A null
   source gives a null result. Class handle elements are not supported. */
bool of_DARRAY_COPY(vthread_t thr, vvp_code_t cp)
{
      vvp_object_t src;
      thr->pop_object(src);
      vvp_darray*src_array = src.peek<vvp_darray>();
      if (!src_array) {
	    thr->push_object(vvp_object_t());
	    return true;
      }

      size_t size = src_array->get_size();
      vvp_object_t obj = new_darray(cp->text, size);
      vvp_darray*dst = obj.peek<vvp_darray>();
      if (obj.peek<vvp_darray_real>()) {
	    copy_darray_words<double>(dst, src_array, size);
      } else if (obj.peek<vvp_darray_string>()) {
	    copy_darray_words<string>(dst, src_array, size);
      } else {
	    copy_darray_words<vvp_vector4_t>(dst, src_array, size);
      }
      thr->push_object(obj);
      return true;
}

bool of_NOOP(vthread_t, vvp_code_t)
{
      return true;
}

/*
 * %nor/r
 */
bool of_NORR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t&val = thr->peek_vec4();
      val = vvp_vector4_t(1, ~val.reduce_or());

      return true;
}

/*
 * Push a null to the object stack.
 */
bool of_NULL(vthread_t thr, vvp_code_t)
{
      vvp_object_t tmp;
      thr->push_object(tmp);
      return true;
}

/*
 * %and/r
 */
bool of_ANDR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t&val = thr->peek_vec4();
      val = vvp_vector4_t(1, val.reduce_and());

      return true;
}

/*
 * %nand/r
 */
bool of_NANDR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t&val = thr->peek_vec4();
      val = vvp_vector4_t(1, ~val.reduce_and());

      return true;
}

/*
 * %or/r
 */
bool of_ORR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t&val = thr->peek_vec4();
      val = vvp_vector4_t(1, val.reduce_or());

      return true;
}

/*
 * %xor/r
 */
bool of_XORR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t&val = thr->peek_vec4();
      val = vvp_vector4_t(1, val.reduce_xor());

      return true;
}

/*
 * %xnor/r
 */
bool of_XNORR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t&val = thr->peek_vec4();
      val = vvp_vector4_t(1, ~val.reduce_xor());

      return true;
}

/*
 * %or
 */
bool of_OR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valb = thr->pop_vec4();
      vvp_vector4_t&vala = thr->peek_vec4();
      vala |= valb;
      return true;
}

/*
 * %nor
 */
bool of_NOR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valr = thr->pop_vec4();
      vvp_vector4_t&vall = thr->peek_vec4();
      assert(vall.size() == valr.size());

      vall |= valr;
      vall.invert();

      return true;
}

/*
 * %pop/obj <num>, <skip>
 */
bool of_POP_OBJ(vthread_t thr, vvp_code_t cp)
{
      unsigned cnt = cp->bit_idx[0];
      unsigned skip = cp->bit_idx[1];

      thr->pop_object(cnt, skip);
      return true;
}

/*
 * %pop/real <number>
 */
bool of_POP_REAL(vthread_t thr, vvp_code_t cp)
{
      unsigned cnt = cp->number;
      thr->pop_real(cnt);
      return true;
}

/*
 *  %pop/str <number>
 */
bool of_POP_STR(vthread_t thr, vvp_code_t cp)
{
      unsigned cnt = cp->number;
      thr->pop_str(cnt);
      return true;
}

/*
 *  %pop/vec4 <number>
 */
bool of_POP_VEC4(vthread_t thr, vvp_code_t cp)
{
      unsigned cnt = cp->number;
      thr->pop_vec4(cnt);
      return true;
}

/*
 * %pow
 * %pow/s
 */
static bool of_POW_base(vthread_t thr, bool signed_flag)
{
      vvp_vector4_t valb = thr->pop_vec4();
      vvp_vector4_t vala = thr->pop_vec4();

      unsigned wid = vala.size();

      vvp_vector2_t xv2 = vvp_vector2_t(vala, true);
      vvp_vector2_t yv2 = vvp_vector2_t(valb, true);


        /* If we have an X or Z in the arguments return X. */
      if (xv2.is_NaN() || yv2.is_NaN()) {
	    vvp_vector4_t tmp (wid, BIT4_X);
	    thr->push_vec4(tmp);
	    return true;
      }

	// Is the exponent negative? If so, table 11-4 in IEEE1800-2023
	// defines what value is returned.
      if (signed_flag && yv2.value(yv2.size()-1)) {
	    thr->push_vec4(pow_negative_exponent(xv2, yv2.value(0), wid));
	    return true;
      }

      vvp_vector2_t result = pow(xv2, yv2);

        /* Copy only what we need of the result. If the result is too
	   small, zero-pad it. */
      for (unsigned jdx = 0;  jdx < wid;  jdx += 1) {
	    if (jdx >= result.size())
		  vala.set_bit(jdx, BIT4_0);
	    else
		  vala.set_bit(jdx, result.value(jdx) ? BIT4_1 : BIT4_0);
      }
      thr->push_vec4(vala);

      return true;
}

bool of_POW(vthread_t thr, vvp_code_t)
{
      return of_POW_base(thr, false);
}

bool of_POW_S(vthread_t thr, vvp_code_t)
{
      return of_POW_base(thr, true);
}

bool of_POW_WR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();
      thr->push_real(pow(l,r));

      return true;
}

/*
 * Preserve the full index until checking the property bounds. Map unknown
 * or overflowing indices to a sentinel that cannot name an array element.
 */
static size_t property_object_index(vthread_t thr, unsigned reg)
{
      if (reg == 0) return 0;
      assert(reg < vthread_s::WORDS_COUNT);
      uint64_t index = thr->words[reg].w_uint;
      if (thr->flags[4] != BIT4_0 || index >= SIZE_MAX) return SIZE_MAX;
      return index;
}

/*
 * %prop/obj <pid>, <idx>
 *
 * Load an object value from the cobject and push it onto the object stack.
 */
bool of_PROP_OBJ(vthread_t thr, vvp_code_t cp)
{
      unsigned pid = cp->number;
      size_t idx = property_object_index(thr, cp->bit_idx[0]);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t val;
      cobj->get_object(pid, val, idx);

      thr->push_object(val);

      return true;
}

static void get_from_obj(unsigned pid, vvp_cobject*cobj, double&val)
{
      val = cobj->get_real(pid);
}

static void get_from_obj(unsigned pid, vvp_cobject*cobj, string&val)
{
      val = cobj->get_string(pid);
}

static void get_from_obj(unsigned pid, vvp_cobject*cobj, vvp_vector4_t&val)
{
      cobj->get_vec4(pid, val);
}

template <typename ELEM>
static bool prop(vthread_t thr, vvp_code_t cp)
{
      unsigned pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      ELEM val;
      get_from_obj(pid, cobj, val);
      vthread_push(thr, val);

      return true;
}

/*
 * %prop/r <pid>
 *
 * Load a real value from the cobject and push it onto the real value
 * stack.
 */
bool of_PROP_R(vthread_t thr, vvp_code_t cp)
{
      return prop<double>(thr, cp);
}

/*
 * %prop/str <pid>
 *
 * Load a string value from the cobject and push it onto the real value
 * stack.
 */
bool of_PROP_STR(vthread_t thr, vvp_code_t cp)
{
      return prop<string>(thr, cp);
}

/*
 * %prop/v <pid>
 *
 * Load a property <pid> from the cobject on the top of the stack into
 * the vector space at <base>.
 */
bool of_PROP_V(vthread_t thr, vvp_code_t cp)
{
      return prop<vvp_vector4_t>(thr, cp);
}

bool of_PUSHI_REAL(vthread_t thr, vvp_code_t cp)
{
      double mant = cp->bit_idx[0];
      uint32_t imant = cp->bit_idx[0];
      int exp = cp->bit_idx[1];

	// Detect +infinity
      if (exp==0x3fff && imant==0) {
	    thr->push_real(INFINITY);
	    return true;
      }
	// Detect -infinity
      if (exp==0x7fff && imant==0) {
	    thr->push_real(-INFINITY);
	    return true;
      }
	// Detect NaN
      if (exp==0x3fff) {
	    thr->push_real(nan(""));
	    return true;
      }

      double sign = (exp & 0x4000)? -1.0 : 1.0;

      exp &= 0x1fff;

      mant = sign * ldexp(mant, exp - 0x1000);
      thr->push_real(mant);
      return true;
}

bool of_PUSHI_STR(vthread_t thr, vvp_code_t cp)
{
      const char*text = cp->text;
      thr->push_str(filter_string(text));
      return true;
}

/*
 * %pushi/vec4 <vala>, <valb>, <wid>
 */
bool of_PUSHI_VEC4(vthread_t thr, vvp_code_t cp)
{
      unsigned wid  = cp->number;

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t val (wid, BIT4_0);
      get_immediate_rval (cp, val);

      thr->push_vec4(val);

      return true;
}

/*
 * %pushv/str
 *   Pops a vec4 value, and pushes a string.
 */
bool of_PUSHV_STR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t vec = thr->pop_vec4();

      size_t slen = (vec.size() + 7)/8;
      vector<char>buf;
      buf.reserve(slen);

      for (size_t idx = 0 ; idx < vec.size() ; idx += 8) {
	    char tmp = 0;
	    size_t trans = 8;
	    if (idx+trans > vec.size())
		  trans = vec.size() - idx;

	    for (size_t bdx = 0 ; bdx < trans ; bdx += 1) {
		  if (vec.value(idx+bdx) == BIT4_1)
			tmp |= 1 << bdx;
	    }

	    if (tmp != 0)
		  buf.push_back(tmp);
      }

      string val;
      for (vector<char>::reverse_iterator cur = buf.rbegin()
		 ; cur != buf.rend() ; ++cur) {
	    val.push_back(*cur);
      }

      thr->push_str(val);

      return true;
}

/*
 * Pop a byte from the vec4 stack and write it to the character of the
 * string that is selected by the index register. Return false if the
 * string is not changed.
 */
static bool pop_putc(vthread_t thr, unsigned muxr, string&str)
{
      int32_t mux = muxr? thr->words[muxr].w_int : 0;

      vvp_vector4_t val = thr->pop_vec4();
      assert(val.size() == 8);

      if (thr->flags[4] == BIT4_1) return false;

      if (mux < 0) return false;

	/* If the index is too big for the string, then give up. */
      if (str.size() <= (size_t)mux) return false;

      char val_str = 0;
      for (size_t idx = 0 ; idx < 8 ; idx += 1) {
	    if (val.value(idx)==BIT4_1) val_str |= 1<<idx;
      }

	// It is a quirk of the Verilog standard that putc(..., 'h00)
	// has no effect. Test for that case here.
      if (val_str == 0) return false;

      str[mux] = val_str;
      return true;
}

/*
 * %putc/str/vec4 <var>, <mux>
 */
bool of_PUTC_STR_VEC4(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      vvp_fun_signal_string*fun = dynamic_cast<vvp_fun_signal_string*> (net->fun);
      assert(fun);

      string tmp = fun->get_string();
      if (pop_putc(thr, cp->bit_idx[0], tmp))
	    vvp_send_string(vvp_net_ptr_t(cp->net, 0), tmp, thr->wt_context);

      return true;
}

template <typename ELEM, class QTYPE>
static bool qinsert(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
      int64_t idx = thr->words[3].w_int;
      ELEM value;
      vvp_net_t*net = cp->net;
      pop_value(thr, value, wid); // Pop the value to store.

      vvp_queue*queue = get_queue_object<QTYPE>(thr, net);
      assert(queue);
      if (idx < 0) {
	    cerr << thr->get_fileline()
	         << "Warning: cannot insert at a negative "
	         << get_queue_type(value)
	         << " index (" << idx << "). ";
	    print_queue_value(value);
	    cerr << " was not added." << endl;
      } else if (thr->flags[4] != BIT4_0) {
	    cerr << thr->get_fileline()
	         << "Warning: cannot insert at an undefined "
	         << get_queue_type(value) << " index. ";
	    print_queue_value(value);
	    cerr << " was not added." << endl;
      } else {
	    unsigned max_size = thr->words[cp->bit_idx[0]].w_int;
	    queue->insert(idx, value, max_size);
      }
      return true;
}

/*
 * %qinsert/real <var-label>
 */
bool of_QINSERT_REAL(vthread_t thr, vvp_code_t cp)
{
      return qinsert<double, vvp_queue_real>(thr, cp);
}

/*
 * %qinsert/str <var-label>
 */
bool of_QINSERT_STR(vthread_t thr, vvp_code_t cp)
{
      return qinsert<string, vvp_queue_string>(thr, cp);
}

/*
 * %qinsert/obj <var-label>, <max-idx>
 */
bool of_QINSERT_OBJ(vthread_t thr, vvp_code_t cp)
{
      return qinsert<vvp_object_t, vvp_queue_object>(thr, cp);
}

/*
 * %qinsert/v <var-label>
 */
bool of_QINSERT_V(vthread_t thr, vvp_code_t cp)
{
      return qinsert<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

/*
 * %qslice
 *
 * Pop the high and low bounds (vec4, signed) and a queue object, and
 * push a new queue holding the elements from low to high, inclusive.
 * The bounds are clamped to the queue. If either bound is X/Z, or the
 * low bound is above the high bound, the new queue is empty.
 */
static bool qslice_bound(const vvp_vector4_t&val, int64_t&res)
{
      unsigned wid = val.size();
      if (wid <= 64) return vector4_to_value(val, res, true);

	// Saturate a value that does not fit in 64 bits. The top bit is
	// the sign.
      bool neg = false;
      bool fits = true;
      for (unsigned idx = 0 ; idx < wid ; idx += 1) {
	    vvp_bit4_t bit = val.value(idx);
	    if (bit == BIT4_X || bit == BIT4_Z) return false;
	    if (idx == wid-1) neg = (bit == BIT4_1);
      }
      for (unsigned idx = 63 ; idx < wid ; idx += 1)
	    if ((val.value(idx) == BIT4_1) != neg) fits = false;
      if (!fits) {
	    res = neg ? INT64_MIN : INT64_MAX;
	    return true;
      }
      return vector4_to_value(vvp_vector4_t(val, 0, 64), res, true);
}

bool of_QSLICE(vthread_t thr, vvp_code_t)
{
      int64_t hi = 0, lo = 0;
      bool defined = qslice_bound(thr->peek_vec4(0), hi);
      defined &= qslice_bound(thr->peek_vec4(1), lo);
      thr->pop_vec4(2);

      vvp_object_t src;
      thr->pop_object(src);

      const vvp_queue*queue = src.peek<vvp_queue>();
      if (!queue) {
	      // A queue that was never written has no object to slice.
	    thr->push_object(src);
	    return true;
      }

      vvp_object_t dup = src.duplicate();
      vvp_queue*res = dup.peek<vvp_queue>();
      int64_t size = res->get_size();
      if (!defined) {
	    res->erase_tail(0);
      } else {
	    if (lo < 0) lo = 0;
	    if (hi >= size) hi = size - 1;
	    if (lo > hi) {
		  res->erase_tail(0);
	    } else {
		  res->erase_tail(hi + 1);
		  for (int64_t idx = 0 ; idx < lo ; idx += 1)
			res->pop_front();
	    }
      }
      thr->push_object(dup);
      return true;
}

/*
 * Helper functions used in the queue pop templates
 */
inline void push_value(vthread_t thr, double value, unsigned)
{
      thr->push_real(value);
}

inline void push_value(vthread_t thr, const string&value, unsigned)
{
      thr->push_str(value);
}

inline void push_value(vthread_t thr, const vvp_object_t&value, unsigned)
{
      thr->push_object(value);
}

inline void push_value(vthread_t thr, const vvp_vector4_t&value, unsigned wid)
{
      assert(wid == value.size());
      thr->push_vec4(value);
}

template <typename ELEM, class QTYPE>
static bool q_pop(vthread_t thr, vvp_code_t cp,
                  void (*get_val_func)(vvp_queue*, ELEM&),
                  const char*loc, unsigned wid)
{
      vvp_net_t*net = cp->net;

      vvp_queue*queue = get_queue_object<QTYPE>(thr, net);
      assert(queue);

      size_t size = queue->get_size();

      ELEM value;
      if (size) {
	    get_val_func(queue, value);
      } else {
	    dq_default(value, wid);
	    cerr << thr->get_fileline()
	         << "Warning: pop_" << loc << "() on empty "
	         << get_queue_type(value) << "." << endl;
      }

      push_value(thr, value, wid);
      return true;
}

template <typename ELEM>
static void get_back_value(vvp_queue*queue, ELEM&value)
{
      queue->get_word(queue->get_size()-1, value);
      queue->pop_back();
}

template <typename ELEM, class QTYPE>
static bool qpop_b(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
      return q_pop<ELEM, QTYPE>(thr, cp, get_back_value<ELEM>, "back", wid);
}

/*
 * %qpop/b/real <var-label>
 */
bool of_QPOP_B_REAL(vthread_t thr, vvp_code_t cp)
{
      return qpop_b<double, vvp_queue_real>(thr, cp);
}

/*
 * %qpop/b/str <var-label>
 */
bool of_QPOP_B_STR(vthread_t thr, vvp_code_t cp)
{
      return qpop_b<string, vvp_queue_string>(thr, cp);
}

/*
 * %qpop/b/obj <var-label>
 */
bool of_QPOP_B_OBJ(vthread_t thr, vvp_code_t cp)
{
      return qpop_b<vvp_object_t, vvp_queue_object>(thr, cp);
}

/*
 * %qpop/b/v <var-label>
 */
bool of_QPOP_B_V(vthread_t thr, vvp_code_t cp)
{
      return qpop_b<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[0]);
}

template <typename ELEM>
static void get_front_value(vvp_queue*queue, ELEM&value)
{
      queue->get_word(0, value);
      queue->pop_front();
}

template <typename ELEM, class QTYPE>
static bool qpop_f(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
      return q_pop<ELEM, QTYPE>(thr, cp, get_front_value<ELEM>, "front", wid);
}


/*
 * %qpop/f/real <var-label>
 */
bool of_QPOP_F_REAL(vthread_t thr, vvp_code_t cp)
{
      return qpop_f<double, vvp_queue_real>(thr, cp);
}

/*
 * %qpop/f/str <var-label>
 */
bool of_QPOP_F_STR(vthread_t thr, vvp_code_t cp)
{
      return qpop_f<string, vvp_queue_string>(thr, cp);
}

/*
 * %qpop/f/obj <var-label>
 */
bool of_QPOP_F_OBJ(vthread_t thr, vvp_code_t cp)
{
      return qpop_f<vvp_object_t, vvp_queue_object>(thr, cp);
}

/*
 * %qpop/f/v <var-label>
 */
bool of_QPOP_F_V(vthread_t thr, vvp_code_t cp)
{
      return qpop_f<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[0]);
}

/*
 * These implement the %release/net and %release/reg instructions. The
 * %release/net instruction applies to a net kind of functor by
 * sending the release/net command to the command port. (See vvp_net.h
 * for details.) The %release/reg instruction is the same, but sends
 * the release/reg command instead. These are very similar to the
 * %deassign instruction.
 */
static bool do_release_vec(vvp_code_t cp, bool net_flag)
{
      vvp_net_t*net = cp->net;
      unsigned base  = cp->bit_idx[0];
      unsigned width = cp->bit_idx[1];

      assert(net->fil);

      if (base >= net->fil->filter_size()) return true;
      if (base+width > net->fil->filter_size())
	    width = net->fil->filter_size() - base;

      bool full_sig = base == 0 && width == net->fil->filter_size();

	// XXXX Can't really do this if this is a partial release?
      net->fil->force_unlink();

	/* Do we release all or part of the net? */
      vvp_net_ptr_t ptr (net, 0);
      if (full_sig) {
	    net->fil->release(ptr, net_flag);
      } else {
	    net->fil->release_pv(ptr, base, width, net_flag);
      }
      net->fun->force_flag(false);

      return true;
}

bool of_RELEASE_NET(vthread_t, vvp_code_t cp)
{
      return do_release_vec(cp, true);
}


bool of_RELEASE_REG(vthread_t, vvp_code_t cp)
{
      return do_release_vec(cp, false);
}

/*
 * %ref/bind <var-label>
 *
 * Pop a reference from the object stack and bind the ref formal
 * <var-label> to it. The formal is in the context that %alloc pushed
 * onto the write context stack, and the reference was made by the
 * caller.
 */
bool of_REF_BIND(vthread_t thr, vvp_code_t cp)
{
      automatic_signal_base*sig = dynamic_cast<automatic_signal_base*> (cp->net->fil);
      assert(sig);

      vvp_object_t ref;
      thr->pop_object(ref);
      sig->bind_ref(thr->wt_context, ref);

      return true;
}

/*
 * %ref/get <var-label>
 *
 * Push the reference that the ref formal <var-label> is bound to, to
 * pass it on to another ref formal.
 */
bool of_REF_GET(vthread_t thr, vvp_code_t cp)
{
      automatic_signal_base*sig = dynamic_cast<automatic_signal_base*> (cp->net->fil);
      assert(sig);

      thr->push_object(sig->bound_ref());

      return true;
}

/*
 * %ref/net <var-label>
 *
 * Push a reference to the variable <var-label>. An automatic variable
 * is in the read context of the thread.
 */
bool of_REF_NET(vthread_t thr, vvp_code_t cp)
{
      thr->push_object(vvp_object_t(new vvp_var_ref(cp->net, thr->rd_context)));

      return true;
}

/*
 * %ref/prop <pid>
 *
 * Pop a class object from the object stack and push a reference to its
 * property <pid>.
 */
bool of_REF_PROP(vthread_t thr, vvp_code_t cp)
{
      vvp_object_t obj;
      thr->pop_object(obj);

      if (obj.peek<vvp_cobject>() == 0) {
	    cerr << thr->get_fileline()
	         << "Error: null object passed as a ref argument." << endl;
	    schedule_stop(0);
	    thr->push_object(vvp_object_t());
	    return true;
      }

      thr->push_object(vvp_object_t(new vvp_var_ref(obj, cp->number)));

      return true;
}

/* The type is 1 for registers and 0 for everything else. */
bool of_RELEASE_WR(vthread_t, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      unsigned type  = cp->bit_idx[0];

      assert(net->fil);
      net->fil->force_unlink();

	// Send a command to this signal to unforce itself.
      vvp_net_ptr_t ptr (net, 0);
      net->fil->release(ptr, type==0);
      return true;
}

bool of_REPLICATE(vthread_t thr, vvp_code_t cp)
{
      int rept = cp->number;
      vvp_vector4_t val = thr->pop_vec4();
      vvp_vector4_t res (val.size() * rept, BIT4_X);

      for (int idx = 0 ; idx < rept ; idx += 1) {
	    res.set_vec(idx * val.size(), val);
      }

      thr->push_vec4(res);

      return true;
}

static void poke_val(vthread_t fun_thr, unsigned depth, double val)
{
      fun_thr->parent->poke_real(depth, val);
}

static void poke_val(vthread_t fun_thr, unsigned depth, const string&val)
{
      fun_thr->parent->poke_str(depth, val);
}

static size_t get_max(vthread_t fun_thr, double&)
{
      return fun_thr->args_real.size();
}

static size_t get_max(vthread_t fun_thr, string&)
{
      return fun_thr->args_str.size();
}

static size_t get_max(vthread_t fun_thr, vvp_vector4_t&)
{
      return fun_thr->args_vec4.size();
}

static unsigned get_depth(vthread_t fun_thr, size_t index, double&)
{
      return fun_thr->args_real[index];
}

static unsigned get_depth(vthread_t fun_thr, size_t index, string&)
{
      return fun_thr->args_str[index];
}

static unsigned get_depth(vthread_t fun_thr, size_t index, vvp_vector4_t&)
{
      return fun_thr->args_vec4[index];
}

static vthread_t get_func(vthread_t thr)
{
      vthread_t fun_thr = thr;

      while (fun_thr->parent_scope->get_type_code() != vpiFunction) {
	    assert(fun_thr->parent);
	    fun_thr = fun_thr->parent;
      }

      return fun_thr;
}

template <typename ELEM>
static bool ret(vthread_t thr, vvp_code_t cp)
{
      size_t index = cp->number;
      ELEM val;
      pop_value(thr, val, 0);

      vthread_t fun_thr = get_func(thr);
      assert(index < get_max(fun_thr, val));

      unsigned depth = get_depth(fun_thr, index, val);
	// Use the depth to put the value into the stack of
	// the parent thread.
      poke_val(fun_thr, depth, val);
      return true;
}

/*
 * %ret/putc/vec4 <index>, <mux>
 */
bool of_RET_PUTC_VEC4(vthread_t thr, vvp_code_t cp)
{
      size_t index = cp->number;

      vthread_t fun_thr = get_func(thr);
      assert(index < fun_thr->args_str.size());

      unsigned depth = fun_thr->args_str[index];
      string tmp = fun_thr->parent->peek_str(depth);
      if (pop_putc(thr, cp->bit_idx[0], tmp))
	    fun_thr->parent->poke_str(depth, tmp);

      return true;
}

/*
 * %ret/real <index>
 */
bool of_RET_REAL(vthread_t thr, vvp_code_t cp)
{
      return ret<double>(thr, cp);
}

/*
 * %ret/str <index>
 */
bool of_RET_STR(vthread_t thr, vvp_code_t cp)
{
      return ret<string>(thr, cp);
}

/*
 * %ret/vec4 <index>, <offset>, <wid>
 */
bool of_RET_VEC4(vthread_t thr, vvp_code_t cp)
{
      size_t index = cp->number;
      unsigned off_index = cp->bit_idx[0];
      unsigned int wid = cp->bit_idx[1];
      vvp_vector4_t&val = thr->peek_vec4();

      vthread_t fun_thr = get_func(thr);
      assert(index < get_max(fun_thr, val));
      assert(val.size() == wid);
      unsigned depth = get_depth(fun_thr, index, val);

      int64_t off = off_index ? thr->words[off_index].w_int : 0;
      unsigned int sig_value_size = fun_thr->parent->peek_vec4(depth).size();

      if (off_index!=0 && thr->flags[4] == BIT4_1) {
	    thr->pop_vec4(1);
	    return true;
      }

      if (!resize_rval_vec(val, off, sig_value_size)) {
	    thr->pop_vec4(1);
	    return true;
      }

      if (off == 0 && val.size() == sig_value_size) {
	    fun_thr->parent->poke_vec4(depth, val);
      } else {
	    vvp_vector4_t tmp_dst = fun_thr->parent->peek_vec4(depth);
	    tmp_dst.set_vec(off, val);
	    fun_thr->parent->poke_vec4(depth, tmp_dst);
      }

      thr->pop_vec4(1);
      return true;
}

static void push_from_parent(vthread_t thr, vthread_t fun_thr, unsigned depth, double&)
{
      thr->push_real(fun_thr->parent->peek_real(depth));
}

static void push_from_parent(vthread_t thr, vthread_t fun_thr, unsigned depth, string&)
{
      thr->push_str(fun_thr->parent->peek_str(depth));
}

static void push_from_parent(vthread_t thr, vthread_t fun_thr, unsigned depth, vvp_vector4_t&)
{
      thr->push_vec4(fun_thr->parent->peek_vec4(depth));
}

template <typename ELEM>
static bool retload(vthread_t thr, vvp_code_t cp)
{
      size_t index = cp->number;
      ELEM type;

      vthread_t fun_thr = get_func(thr);
      assert(index < get_max(fun_thr, type));

      unsigned depth = get_depth(fun_thr, index, type);
	// Use the depth to extract the values from the stack
	// of the parent thread.
      push_from_parent(thr, fun_thr, depth, type);
      return true;
}

/*
 * %retload/real <index>
 */
bool of_RETLOAD_REAL(vthread_t thr, vvp_code_t cp)
{
      return retload<double>(thr, cp);
}

/*
 * %retload/str <index>
 */
bool of_RETLOAD_STR(vthread_t thr, vvp_code_t cp)
{
      return retload<string>(thr, cp);
}

/*
 * %retload/vec4 <index>
 */
bool of_RETLOAD_VEC4(vthread_t thr, vvp_code_t cp)
{
      return retload<vvp_vector4_t>(thr, cp);
}

/*
 * %scopy
 *
 * Pop the top item from the object stack, and shallow_copy() that item into
 * the new top of the object stack. This will copy at many items as needed
 * from the source object to fill the target object. If the target object is
 * larger then the source object, then some items will be left unchanged.
 *
 * The object may be any kind of object that supports shallow_copy(),
 * including dynamic arrays and class objects.
 */
bool of_SCOPY(vthread_t thr, vvp_code_t)
{
      vvp_object_t tmp;
      thr->pop_object(tmp);

      vvp_object_t&dest = thr->peek_object();
        // If it is null there is nothing to copy
      if (!tmp.test_nil())
	    dest.shallow_copy(tmp);

      return true;
}

static void thread_peek(vthread_t thr, double&value)
{
      value = thr->peek_real(0);
}

static void thread_peek(vthread_t thr, string&value)
{
      value = thr->peek_str(0);
}

static void thread_peek(vthread_t thr, vvp_vector4_t&value)
{
      value = thr->peek_vec4(0);
}

template <typename ELEM>
static bool set_dar_obj(vthread_t thr, vvp_code_t cp)
{
      unsigned adr = thr->words[cp->number].w_int;

      ELEM value;
      thread_peek(thr, value);

      vvp_object_t&top = thr->peek_object();
      vvp_darray*darray = top.peek<vvp_darray>();
      assert(darray);

      darray->set_word(adr, value);
      return true;
}

/*
 * %set/dar/obj/real <index>
 */
bool of_SET_DAR_OBJ_REAL(vthread_t thr, vvp_code_t cp)
{
      return set_dar_obj<double>(thr, cp);
}

/*
 * %set/dar/obj/str <index>
 */
bool of_SET_DAR_OBJ_STR(vthread_t thr, vvp_code_t cp)
{
      return set_dar_obj<string>(thr, cp);
}

/*
 * %set/dar/obj/vec4 <index>
 */
bool of_SET_DAR_OBJ_VEC4(vthread_t thr, vvp_code_t cp)
{
      return set_dar_obj<vvp_vector4_t>(thr, cp);
}

/*
 * %shiftl <idx>
 *
 * Pop the operand, then push the result.
 */
bool of_SHIFTL(vthread_t thr, vvp_code_t cp)
{
      int use_index = cp->number;
      uint64_t shift = thr->words[use_index].w_uint;

      vvp_vector4_t&val = thr->peek_vec4();
      unsigned wid  = val.size();

      if (thr->flags[4] == BIT4_1) {
	      // The result is 'bx if the shift amount is undefined
	    val = vvp_vector4_t(wid, BIT4_X);

      } else if (thr->flags[4] == BIT4_X || shift >= wid) {
	      // Shift is so big that all value is shifted out. Write
	      // a constant 0 result.
	    val = vvp_vector4_t(wid, BIT4_0);

      } else if (shift > 0) {
	    vvp_vector4_t blk = val.subvalue(0, wid-shift);
	    vvp_vector4_t tmp (shift, BIT4_0);
	    val.set_vec(0, tmp);
	    val.set_vec(shift, blk);
      }

      return true;
}

/*
 * %shiftr <idx>
 * This is an unsigned right shift. The <idx> is a number that selects
 * the index register with the amount of the shift. This instruction
 * checks flag bit 4, which will be true if the shift is invalid.
 */
bool of_SHIFTR(vthread_t thr, vvp_code_t cp)
{
      int use_index = cp->number;
      uint64_t shift = thr->words[use_index].w_uint;

      vvp_vector4_t val = thr->pop_vec4();
      unsigned wid  = val.size();

      if (thr->flags[4] == BIT4_1) {
	    val = vvp_vector4_t(wid, BIT4_X);

      } else if (thr->flags[4] == BIT4_X || shift > wid) {
	    val = vvp_vector4_t(wid, BIT4_0);

      } else if (shift > 0) {
	    vvp_vector4_t blk = val.subvalue(shift, wid-shift);
	    vvp_vector4_t tmp (shift, BIT4_0);
	    val.set_vec(0, blk);
	    val.set_vec(wid-shift, tmp);
      }

      thr->push_vec4(val);
      return true;
}

/*
 *  %shiftr/s <wid>
 */
bool of_SHIFTR_S(vthread_t thr, vvp_code_t cp)
{
      int use_index = cp->number;
      uint64_t shift = thr->words[use_index].w_uint;

      vvp_vector4_t val = thr->pop_vec4();
      unsigned wid  = val.size();

      vvp_bit4_t sign_bit = val.value(val.size()-1);

      if (thr->flags[4] == BIT4_1) {
	    val = vvp_vector4_t(wid, BIT4_X);

      } else if (thr->flags[4] == BIT4_X || shift > wid) {
	    val = vvp_vector4_t(wid, sign_bit);

      } else if (shift > 0) {
	    vvp_vector4_t blk = val.subvalue(shift, wid-shift);
	    vvp_vector4_t tmp (shift, sign_bit);
	    val.set_vec(0, blk);
	    val.set_vec(wid-shift, tmp);
      }

      thr->push_vec4(val);
      return true;
}

/*
 * %split/vec4 <wid>
 *   Pop 1 value,
 *   Take <wid> bits from the lsb,
 *   Push the remaining msb,
 *   Push the lsb.
 */
bool of_SPLIT_VEC4(vthread_t thr, vvp_code_t cp)
{
      unsigned lsb_wid = cp->number;

      vvp_vector4_t&val = thr->peek_vec4();
      assert(lsb_wid < val.size());

      vvp_vector4_t lsb = val.subvalue(0, lsb_wid);
      val = val.subvalue(lsb_wid, val.size()-lsb_wid);

      thr->push_vec4(lsb);
      return true;
}

/*
 * The following are used to allow the darray templates to print correctly.
 */
inline static string get_darray_type(double&)
{
      return "darray<real>";
}

inline static string get_darray_type(vvp_object_t&)
{
      return "darray<object>";
}

inline static string get_darray_type(string&)
{
      return "darray<string>";
}

inline static string get_darray_type(const vvp_vector4_t&value)
{
      ostringstream buf;
      buf << "darray<vector[" << value.size() << "]>";
      string res = buf.str();
      return res;
}

/*
 * The following are used to allow a common template to be written for
 * darray real/string/vec4 operations
 */
inline static void dar_pop_value(vthread_t thr, double&value)
{
      value = thr->pop_real();
}

inline static void dar_pop_value(vthread_t thr, string&value)
{
      value = thr->pop_str();
}

inline static void dar_pop_value(vthread_t thr, vvp_object_t&value)
{
      thr->pop_object(value);
}

inline static void dar_pop_value(vthread_t thr, vvp_vector4_t&value)
{
      value = thr->pop_vec4();
}

template <typename ELEM>
static void store_dar_word(vthread_t thr, vvp_darray*darray, ELEM&value)
{
      int64_t adr = thr->words[3].w_int;

      if (adr < 0)
	    cerr << thr->get_fileline()
	         << "Warning: cannot write to a negative " << get_darray_type(value)
	         << " index (" << adr << ")." << endl;
      else if (thr->flags[4] != BIT4_0)
	    cerr << thr->get_fileline()
	         << "Warning: cannot write to an undefined " << get_darray_type(value)
	         << " index." << endl;
      else if (darray)
	    darray->set_word(adr, value);
      else
	    cerr << thr->get_fileline()
	         << "Warning: cannot write to an undefined " << get_darray_type(value)
	         << "." << endl;
}

template <typename ELEM>
static bool store_dar(vthread_t thr, vvp_code_t cp)
{
      ELEM value;
	// FIXME: Can we get the size of the underlying array element
	//        and then use the normal pop_value?
      dar_pop_value(thr, value);

      vvp_net_t*net = cp->net;
      assert(net);

      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*> (net->fun);
      assert(obj);

      store_dar_word(thr, obj->get_object().peek<vvp_darray>(), value);
      return true;
}

template <typename ELEM>
static bool store_prop_dar(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;
      ELEM value;
      dar_pop_value(thr, value);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t pobj;
      cobj->get_object(pid, pobj, 0);

      store_dar_word(thr, pobj.peek<vvp_darray>(), value);
      return true;
}

/*
 * %store/dar/real <var>
 */
bool of_STORE_DAR_R(vthread_t thr, vvp_code_t cp)
{
      return store_dar<double>(thr, cp);
}

/*
 * %store/dar/str <var>
 */
bool of_STORE_DAR_STR(vthread_t thr, vvp_code_t cp)
{
      return store_dar<string>(thr, cp);
}

/*
 * %store/dar/obj <var>
 */
bool of_STORE_DAR_OBJ(vthread_t thr, vvp_code_t cp)
{
      return store_dar<vvp_object_t>(thr, cp);
}

/*
 * %store/dar/vec4 <var>
 */
bool of_STORE_DAR_VEC4(vthread_t thr, vvp_code_t cp)
{
      return store_dar<vvp_vector4_t>(thr, cp);
}

/*
 * %store/prop/dar/r <pid>
 * %store/prop/dar/str <pid>
 * %store/prop/dar/vec4 <pid>
 *   Indexed write of a queue/dynamic-array class property; object on
 *   the object stack, index in words[3] (same as %store/dar/vec4).
 */
bool of_STORE_PROP_DAR_R(vthread_t thr, vvp_code_t cp)
{
      return store_prop_dar<double>(thr, cp);
}

bool of_STORE_PROP_DAR_STR(vthread_t thr, vvp_code_t cp)
{
      return store_prop_dar<string>(thr, cp);
}

bool of_STORE_PROP_DAR_VEC4(vthread_t thr, vvp_code_t cp)
{
      return store_prop_dar<vvp_vector4_t>(thr, cp);
}

bool of_STORE_OBJ(vthread_t thr, vvp_code_t cp)
{
	/* set the value into port 0 of the destination. */
      vvp_net_ptr_t ptr (cp->net, 0);

      vvp_object_t val;
      thr->pop_object(val);

      vvp_send_object(ptr, val, thr->wt_context);

      return true;
}

/*
 * %store/obja <array-label> <index>
 */
bool of_STORE_OBJA(vthread_t thr, vvp_code_t cp)
{
      unsigned idx = cp->bit_idx[0];
      unsigned adr = thr->words[idx].w_int;

      vvp_object_t val;
      thr->pop_object(val);

      cp->array->set_word(adr, val);

      return true;
}


/*
 * %store/prop/obj <pid>, <idx>
 *
 * Pop an object value from the object stack, and store the value into
 * the property of the object references by the top of the stack. Do NOT
 * pop the object stack.
 */
bool of_STORE_PROP_OBJ(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;
      size_t idx = property_object_index(thr, cp->bit_idx[0]);

      vvp_object_t val;
      thr->pop_object(val);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      cobj->set_object(pid, val, idx);

      return true;
}

static void pop_prop_val(vthread_t thr, double&val, unsigned)
{
      val = thr->pop_real();
}

static void pop_prop_val(vthread_t thr, string&val, unsigned)
{
      val = thr->pop_str();
}

static void pop_prop_val(vthread_t thr, vvp_vector4_t&val, unsigned wid)
{
      val = thr->pop_vec4();
      assert(val.size() >= wid);
      val.resize(wid);
}

static void set_val(vvp_cobject*cobj, size_t pid, const double&val)
{
      cobj->set_real(pid, val);
}

static void set_val(vvp_cobject*cobj, size_t pid, const string&val)
{
      cobj->set_string(pid, val);
}

static void set_val(vvp_cobject*cobj, size_t pid, const vvp_vector4_t&val)
{
      cobj->set_vec4(pid, val);
}

template <typename ELEM>
static bool store_prop(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
      size_t pid = cp->number;
      ELEM val;
      pop_prop_val(thr, val, wid); // Pop the value to store.

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      set_val(cobj, pid, val);

      return true;
}

/*
 * %store/prop/r <id>
 *
 * Pop a real value from the real stack, and store the value into the
 * property of the object references by the top of the stack. Do NOT
 * pop the object stack.
 */
bool of_STORE_PROP_R(vthread_t thr, vvp_code_t cp)
{
      return store_prop<double>(thr, cp);
}

/*
 * %store/prop/str <id>
 *
 * Pop a string value from the string stack, and store the value into
 * the property of the object references by the top of the stack. Do NOT
 * pop the object stack.
 */
bool of_STORE_PROP_STR(vthread_t thr, vvp_code_t cp)
{
      return store_prop<string>(thr, cp);
}

/*
 * %store/prop/v <pid>, <wid>
 *
 * Store vector value into property <id> of cobject in the top of the
 * stack. Do NOT pop the object stack.
 */
bool of_STORE_PROP_V(vthread_t thr, vvp_code_t cp)
{
      return store_prop<vvp_vector4_t>(thr, cp, cp->bit_idx[0]);
}

/*
 * %store/prop/v/off <pid>, <off>, <wid>
 *
 * Store vector value into a part of the property <id> of cobject in the
 * top of the stack. The <off> is the index register with the offset of the
 * part, or 0 for offset 0. Do NOT pop the object stack.
 */
bool of_STORE_PROP_V_OFF(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;
      unsigned off_index = cp->bit_idx[0];
      unsigned wid = cp->bit_idx[1];
      int64_t off = off_index ? thr->words[off_index].w_int : 0;

      vvp_vector4_t val;
      pop_prop_val(thr, val, wid); // Pop the value to store.

	// If there is a problem loading the index register, flags-4
	// will be set to 1, and we know here to skip the actual assignment.
      if (off_index != 0 && thr->flags[4] == BIT4_1)
	    return true;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_vector4_t prop_val;
      cobj->get_vec4(pid, prop_val);
      if (!resize_rval_vec(val, off, prop_val.size()))
	    return true;

      prop_val.set_vec(off, val);
      cobj->set_vec4(pid, prop_val);

      return true;
}

template <class QTYPE>
static QTYPE* get_queue_prop(vvp_cobject*cobj, size_t pid, unsigned word_wid)
{
      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      QTYPE* queue = qobj.peek<QTYPE>();
      if (queue == 0) {
	    queue = make_queue<QTYPE>(word_wid);
	    vvp_object_t val(queue);
	    cobj->set_object(pid, val, 0);
      }
      return queue;
}

template <typename ELEM, class QTYPE>
static bool store_prop_qb(vthread_t thr, vvp_code_t cp, unsigned wid)
{
      size_t pid = cp->number;
      ELEM value;
      unsigned max_size = thr->words[cp->bit_idx[0]].w_uint;
      pop_value(thr, value, wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      QTYPE* queue = get_queue_prop<QTYPE>(cobj, pid, wid);
      assert(queue);
      queue->push_back(value, max_size);
      return true;
}

template <typename ELEM, class QTYPE>
static bool store_prop_qf(vthread_t thr, vvp_code_t cp, unsigned wid)
{
      size_t pid = cp->number;
      ELEM value;
      unsigned max_size = thr->words[cp->bit_idx[0]].w_uint;
      pop_value(thr, value, wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      QTYPE* queue = get_queue_prop<QTYPE>(cobj, pid, wid);
      assert(queue);
      queue->push_front(value, max_size);
      return true;
}

bool of_STORE_PROP_QB_R(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qb<double, vvp_queue_real>(thr, cp, 0);
}

bool of_STORE_PROP_QB_STR(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qb<string, vvp_queue_string>(thr, cp, 0);
}

bool of_STORE_PROP_QB_V(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qb<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

bool of_STORE_PROP_QF_R(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qf<double, vvp_queue_real>(thr, cp, 0);
}

bool of_STORE_PROP_QF_STR(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qf<string, vvp_queue_string>(thr, cp, 0);
}

bool of_STORE_PROP_QF_V(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qf<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

template <typename ELEM, class QTYPE>
static bool qinsert_prop(vthread_t thr, vvp_code_t cp, unsigned wid)
{
      int64_t idx = thr->words[3].w_int;
      ELEM value;
      size_t pid = cp->number;
      pop_value(thr, value, wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      QTYPE* queue = get_queue_prop<QTYPE>(cobj, pid, wid);
      assert(queue);
      if (idx < 0) {
	    cerr << thr->get_fileline()
	         << "Warning: cannot insert at a negative "
	         << get_queue_type(value)
	         << " index (" << idx << "). ";
	    print_queue_value(value);
	    cerr << " was not added." << endl;
      } else if (thr->flags[4] != BIT4_0) {
	    cerr << thr->get_fileline()
	         << "Warning: cannot insert at an undefined "
	         << get_queue_type(value) << " index. ";
	    print_queue_value(value);
	    cerr << " was not added." << endl;
      } else {
	    unsigned max_size = thr->words[cp->bit_idx[0]].w_int;
	    queue->insert(idx, value, max_size);
      }
      return true;
}

bool of_QINSERT_PROP_R(vthread_t thr, vvp_code_t cp)
{
      return qinsert_prop<double, vvp_queue_real>(thr, cp, 0);
}

bool of_QINSERT_PROP_STR(vthread_t thr, vvp_code_t cp)
{
      return qinsert_prop<string, vvp_queue_string>(thr, cp, 0);
}

bool of_QINSERT_PROP_V(vthread_t thr, vvp_code_t cp)
{
      return qinsert_prop<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

template <typename ELEM, class QTYPE>
static bool q_pop_prop(vthread_t thr, vvp_code_t cp,
                       void (*get_val_func)(vvp_queue*, ELEM&),
                       const char*loc, unsigned wid)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      QTYPE* queue = get_queue_prop<QTYPE>(cobj, pid, wid);
      assert(queue);

      size_t size = queue->get_size();

      ELEM value;
      if (size) {
	    get_val_func(queue, value);
      } else {
	    dq_default(value, wid);
	    cerr << thr->get_fileline()
	         << "Warning: pop_" << loc << "() on empty "
	         << get_queue_type(value) << "." << endl;
      }

      push_value(thr, value, wid);
      return true;
}

template <typename ELEM, class QTYPE>
static bool qpop_b_prop(vthread_t thr, vvp_code_t cp, unsigned wid)
{
      return q_pop_prop<ELEM, QTYPE>(thr, cp, get_back_value<ELEM>, "back", wid);
}

template <typename ELEM, class QTYPE>
static bool qpop_f_prop(vthread_t thr, vvp_code_t cp, unsigned wid)
{
      return q_pop_prop<ELEM, QTYPE>(thr, cp, get_front_value<ELEM>, "front", wid);
}

bool of_QPOP_PROP_B_REAL(vthread_t thr, vvp_code_t cp)
{
      return qpop_b_prop<double, vvp_queue_real>(thr, cp, 0);
}

bool of_QPOP_PROP_B_STR(vthread_t thr, vvp_code_t cp)
{
      return qpop_b_prop<string, vvp_queue_string>(thr, cp, 0);
}

bool of_QPOP_PROP_B_V(vthread_t thr, vvp_code_t cp)
{
      return qpop_b_prop<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[0]);
}

bool of_QPOP_PROP_F_REAL(vthread_t thr, vvp_code_t cp)
{
      return qpop_f_prop<double, vvp_queue_real>(thr, cp, 0);
}

bool of_QPOP_PROP_F_STR(vthread_t thr, vvp_code_t cp)
{
      return qpop_f_prop<string, vvp_queue_string>(thr, cp, 0);
}

bool of_QPOP_PROP_F_V(vthread_t thr, vvp_code_t cp)
{
      return qpop_f_prop<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[0]);
}

static vvp_vector4_t queue_unique_ulong_to_vec4(unsigned long ul, unsigned bits)
{
      vvp_vector4_t val(bits, BIT4_0);
      for (unsigned idx = 0; idx < bits && idx < 8 * sizeof(unsigned long); idx += 1) {
	    if (ul & 1UL) {
		  val.set_bit(idx, BIT4_1);
	    } else {
		  val.set_bit(idx, BIT4_0);
	    }
	    ul >>= 1;
      }
      return val;
}

template <class SRC> static vvp_queue_vec4* queue_run_unique_src(SRC* src,
								 unsigned wid,
								 bool as_index)
{
	/* An index result is a 32 bit value, not a queue element. */
      vvp_queue_vec4* dst = new vvp_queue_vec4(as_index ? 32 : wid);
      if (!src) return dst;
      size_t n = src->get_size();
      for (size_t i = 0; i < n; i += 1) {
	    vvp_vector4_t vi(wid);
	    src->get_word(i, vi);
	    bool seen = false;
	    for (size_t j = 0; j < i; j += 1) {
		  vvp_vector4_t vj(wid);
		  src->get_word(j, vj);
		  if (vi.eeq(vj)) {
			seen = true;
			break;
		  }
	    }
	    if (seen) continue;
	    if (as_index) {
		  dst->push_back(queue_unique_ulong_to_vec4((unsigned long)i, 32), 0);
	    } else {
		  dst->push_back(vi, 0);
	    }
      }
      return dst;
}

template <class SRC>
static vvp_queue_vec4* queue_run_find_matches_src(SRC* src, unsigned wid,
						  const vvp_vector4_t& cmp,
						  bool as_index)
{
      vvp_queue_vec4* dst = new vvp_queue_vec4(as_index ? 32 : wid);
      if (!src) return dst;
      size_t n = src->get_size();
      for (size_t i = 0; i < n; i += 1) {
	    vvp_vector4_t vi(wid);
	    src->get_word(i, vi);
	    if (vi.eeq(cmp)) {
		  if (as_index) {
			dst->push_back(queue_unique_ulong_to_vec4((unsigned long)i, 32), 0);
		  } else {
			dst->push_back(vi, 0);
		  }
	    }
      }
      return dst;
}

/* Array/queue locator methods return a queue with 0 or 1 elements (LRM). */
template <class SRC>
static vvp_queue_vec4* queue_find_first_last_to_queue_src(SRC* src,
							  unsigned wid,
							  const vvp_vector4_t& cmp,
							  bool want_first,
							  bool want_index)
{
      vvp_queue_vec4* dst = new vvp_queue_vec4(want_index ? 32 : wid);
      if (!src || src->get_size() == 0) return dst;
      size_t n = src->get_size();
      if (want_first) {
	    for (size_t i = 0; i < n; i += 1) {
		  vvp_vector4_t vi(wid);
		  src->get_word(i, vi);
		  if (vi.eeq(cmp)) {
			if (want_index) {
			      dst->push_back(
				  queue_unique_ulong_to_vec4((unsigned long)i, 32),
				  0);
			} else {
			      dst->push_back(vi, 0);
			}
			return dst;
		  }
	    }
      } else {
	    for (size_t i = n; i > 0; ) {
		  i -= 1;
		  vvp_vector4_t vi(wid);
		  src->get_word(i, vi);
		  if (vi.eeq(cmp)) {
			if (want_index) {
			      dst->push_back(
				  queue_unique_ulong_to_vec4((unsigned long)i, 32),
				  0);
			} else {
			      dst->push_back(vi, 0);
			}
			return dst;
		  }
	    }
      }
      return dst;
}

/* min()/max() return one element with the selected extremum. */
template <class SRC>
static vvp_queue_vec4* queue_run_min_max_src(SRC* src, unsigned wid,
					     bool want_max, bool is_signed)
{
      vvp_queue_vec4* dst = new vvp_queue_vec4(wid);
      if (!src || src->get_size() == 0) return dst;

      vvp_vector4_t best(wid);
      src->get_word(0, best);

      size_t n = src->get_size();
      for (size_t i = 1 ; i < n ; i += 1) {
	    vvp_vector4_t vi(wid);
	    src->get_word(i, vi);

	    vvp_bit4_t ge = is_signed ? compare_gtge_signed(vi, best, BIT4_1)
				      : compare_gtge(vi, best, BIT4_1);
	    bool replace = want_max ? (ge == BIT4_1) : (ge == BIT4_0);
	    if (replace) best = vi;
      }

      dst->push_back(best, 0);
      return dst;
}

template <class SRC> static vvp_queue_real*
queue_run_unique_real_src(SRC* src)
{
      vvp_queue_real* dst = new vvp_queue_real();
      if (!src) return dst;
      size_t n = src->get_size();
      for (size_t i = 0; i < n; i += 1) {
	    double vi;
	    src->get_word(i, vi);
	    bool seen = false;
	    for (size_t j = 0; j < i; j += 1) {
		  double vj;
		  src->get_word(j, vj);
		  if (vi == vj) { seen = true; break; }
	    }
	    if (seen) continue;
	    dst->push_back(vi, 0);
      }
      return dst;
}


template <class SRC> static vvp_queue_string*
queue_run_unique_string_src(SRC* src)
{
      vvp_queue_string* dst = new vvp_queue_string();
      if (!src) return dst;
      size_t n = src->get_size();
      for (size_t i = 0; i < n; i += 1) {
	    std::string vi;
	    src->get_word(i, vi);
	    bool seen = false;
	    for (size_t j = 0; j < i; j += 1) {
		  std::string vj;
		  src->get_word(j, vj);
		  if (vi == vj) { seen = true; break; }
	    }
	    if (seen) continue;
	    dst->push_back(vi, 0);
      }
      return dst;
}


/* Element kind of a queue/dynamic array: 0 vec4, 1 real, 2 string. */
static int queue_darray_elem_kind(vvp_darray* da)
{
      if (!da) return 0;
      if (dynamic_cast<vvp_queue_real*>(da) ||
	  dynamic_cast<vvp_darray_real*>(da)) return 1;
      if (dynamic_cast<vvp_queue_string*>(da) ||
	  dynamic_cast<vvp_darray_string*>(da)) return 2;
      return 0;
}

/* Indices of the first element of each distinct key value. vec4 keys use
   case equality, so X and Z each form their own group. */
static void queue_key_first_indices(vvp_darray* keys, unsigned key_wid,
				    int key_kind, std::vector<size_t>&out)
{
      if (!keys) return;
      size_t n = keys->get_size();
      for (size_t i = 0; i < n; i += 1) {
	    bool seen = false;
	    if (key_kind == 1) {
		  double vi;
		  keys->get_word(i, vi);
		  for (size_t j = 0; j < i; j += 1) {
			double vj;
			keys->get_word(j, vj);
			if (vi == vj) { seen = true; break; }
		  }
	    } else if (key_kind == 2) {
		  std::string vi;
		  keys->get_word(i, vi);
		  for (size_t j = 0; j < i; j += 1) {
			std::string vj;
			keys->get_word(j, vj);
			if (vi == vj) { seen = true; break; }
		  }
	    } else {
		  vvp_vector4_t vi(key_wid);
		  keys->get_word(i, vi);
		  for (size_t j = 0; j < i; j += 1) {
			vvp_vector4_t vj(key_wid);
			keys->get_word(j, vj);
			if (vi.eeq(vj)) { seen = true; break; }
		  }
	    }
	    if (!seen) out.push_back(i);
      }
}

/* Collect the source elements at the given indices into a new queue. */
static vvp_object_t queue_gather_indices(vvp_darray* src,
					 const std::vector<size_t>&idx,
					 unsigned elem_wid, int elem_kind)
{
      if (elem_kind == 1) {
	    vvp_queue_real* dst = new vvp_queue_real();
	    if (src) for (size_t k = 0; k < idx.size(); k += 1) {
		  double val;
		  src->get_word(idx[k], val);
		  dst->push_back(val, 0);
	    }
	    return vvp_object_t(dst);
      }
      if (elem_kind == 2) {
	    vvp_queue_string* dst = new vvp_queue_string();
	    if (src) for (size_t k = 0; k < idx.size(); k += 1) {
		  std::string val;
		  src->get_word(idx[k], val);
		  dst->push_back(val, 0);
	    }
	    return vvp_object_t(dst);
      }
      vvp_queue_vec4* dst = new vvp_queue_vec4(elem_wid);
      if (src) for (size_t k = 0; k < idx.size(); k += 1) {
	    vvp_vector4_t val(elem_wid);
	    src->get_word(idx[k], val);
	    dst->push_back(val, 0);
      }
      return vvp_object_t(dst);
}

template <class SRC> static vvp_queue_real*
queue_run_min_max_real_src(SRC* src, bool want_max)
{
      vvp_queue_real* dst = new vvp_queue_real();
      if (!src || src->get_size() == 0) return dst;
      double best;
      src->get_word(0, best);
      size_t n = src->get_size();
      for (size_t i = 1; i < n; i += 1) {
	    double v;
	    src->get_word(i, v);
	    bool replace = want_max ? (v > best) : (v < best);
	    if (replace) best = v;
      }
      dst->push_back(best, 0);
      return dst;
}

template <class SRC> static vvp_queue_string*
queue_run_min_max_string_src(SRC* src, bool want_max)
{
      vvp_queue_string* dst = new vvp_queue_string();
      if (!src || src->get_size() == 0) return dst;
      std::string best;
      src->get_word(0, best);
      size_t n = src->get_size();
      for (size_t i = 1; i < n; i += 1) {
	    std::string v;
	    src->get_word(i, v);
	    bool replace = want_max ? (v > best) : (v < best);
	    if (replace) best = v;
      }
      dst->push_back(best, 0);
      return dst;
}

bool of_QUEUE_UNIQUE_OBJ_R(vthread_t thr, vvp_code_t cp)
{
      (void) cp;
      vvp_object_t src_obj;
      thr->pop_object(src_obj);
      vvp_darray* dsrc = src_obj.peek<vvp_darray>();
      vvp_queue_real* dst;
      vvp_queue_real* q = dynamic_cast<vvp_queue_real*>(dsrc);
      if (q) {
	    dst = queue_run_unique_real_src(q);
      } else {
	    vvp_darray_real* a = dynamic_cast<vvp_darray_real*>(dsrc);
	    dst = a ? queue_run_unique_real_src(a) : new vvp_queue_real();
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_UNIQUE_OBJ_S(vthread_t thr, vvp_code_t cp)
{
      (void) cp;
      vvp_object_t src_obj;
      thr->pop_object(src_obj);
      vvp_darray* dsrc = src_obj.peek<vvp_darray>();
      vvp_queue_string* dst;
      vvp_queue_string* q = dynamic_cast<vvp_queue_string*>(dsrc);
      if (q) {
	    dst = queue_run_unique_string_src(q);
      } else {
	    vvp_darray_string* a = dynamic_cast<vvp_darray_string*>(dsrc);
	    dst = a ? queue_run_unique_string_src(a) : new vvp_queue_string();
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_MIN_OBJ_R(vthread_t thr, vvp_code_t cp)
{
      (void) cp;
      vvp_object_t src_obj;
      thr->pop_object(src_obj);
      vvp_darray* dsrc = src_obj.peek<vvp_darray>();
      vvp_queue_real* dst;
      vvp_queue_real* q = dynamic_cast<vvp_queue_real*>(dsrc);
      if (q) {
	    dst = queue_run_min_max_real_src(q, false);
      } else {
	    vvp_darray_real* a = dynamic_cast<vvp_darray_real*>(dsrc);
	    dst = a ? queue_run_min_max_real_src(a, false) : new vvp_queue_real();
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_MIN_OBJ_S(vthread_t thr, vvp_code_t cp)
{
      (void) cp;
      vvp_object_t src_obj;
      thr->pop_object(src_obj);
      vvp_darray* dsrc = src_obj.peek<vvp_darray>();
      vvp_queue_string* dst;
      vvp_queue_string* q = dynamic_cast<vvp_queue_string*>(dsrc);
      if (q) {
	    dst = queue_run_min_max_string_src(q, false);
      } else {
	    vvp_darray_string* a = dynamic_cast<vvp_darray_string*>(dsrc);
	    dst = a ? queue_run_min_max_string_src(a, false)
		    : new vvp_queue_string();
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_MAX_OBJ_R(vthread_t thr, vvp_code_t cp)
{
      (void) cp;
      vvp_object_t src_obj;
      thr->pop_object(src_obj);
      vvp_darray* dsrc = src_obj.peek<vvp_darray>();
      vvp_queue_real* dst;
      vvp_queue_real* q = dynamic_cast<vvp_queue_real*>(dsrc);
      if (q) {
	    dst = queue_run_min_max_real_src(q, true);
      } else {
	    vvp_darray_real* a = dynamic_cast<vvp_darray_real*>(dsrc);
	    dst = a ? queue_run_min_max_real_src(a, true) : new vvp_queue_real();
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_MAX_OBJ_S(vthread_t thr, vvp_code_t cp)
{
      (void) cp;
      vvp_object_t src_obj;
      thr->pop_object(src_obj);
      vvp_darray* dsrc = src_obj.peek<vvp_darray>();
      vvp_queue_string* dst;
      vvp_queue_string* q = dynamic_cast<vvp_queue_string*>(dsrc);
      if (q) {
	    dst = queue_run_min_max_string_src(q, true);
      } else {
	    vvp_darray_string* a = dynamic_cast<vvp_darray_string*>(dsrc);
	    dst = a ? queue_run_min_max_string_src(a, true)
		    : new vvp_queue_string();
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);
      vvp_net_t* net = cp->net;
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_run_find_matches_src(qsrc, wid, cmp, false);
      else if (dsrc) dst = queue_run_find_matches_src(dsrc, wid, cmp, false);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_run_find_matches_src(src, wid, cmp, false);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_PROP_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst = qsrc ? queue_run_find_matches_src(qsrc, wid, cmp, false)
				 : queue_run_find_matches_src(dsrc, wid, cmp, false);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_INDEX_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);
      vvp_net_t* net = cp->net;
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_run_find_matches_src(qsrc, wid, cmp, true);
      else if (dsrc) dst = queue_run_find_matches_src(dsrc, wid, cmp, true);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_run_find_matches_src(src, wid, cmp, true);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_INDEX_PROP_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst = qsrc ? queue_run_find_matches_src(qsrc, wid, cmp, true)
				 : queue_run_find_matches_src(dsrc, wid, cmp, true);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_FIRST_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);
      vvp_net_t* net = cp->net;
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_find_first_last_to_queue_src(qsrc, wid, cmp, true, false);
      else if (dsrc) dst = queue_find_first_last_to_queue_src(dsrc, wid, cmp, true, false);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_find_first_last_to_queue_src(src, wid, cmp, true, false);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_FIRST_PROP_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst =
	    qsrc ? queue_find_first_last_to_queue_src(qsrc, wid, cmp, true, false)
		 : queue_find_first_last_to_queue_src(dsrc, wid, cmp, true, false);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_FIRST_INDEX_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);
      vvp_net_t* net = cp->net;
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_find_first_last_to_queue_src(qsrc, wid, cmp, true, true);
      else if (dsrc) dst = queue_find_first_last_to_queue_src(dsrc, wid, cmp, true, true);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_find_first_last_to_queue_src(src, wid, cmp, true, true);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_FIRST_INDEX_PROP_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst =
	    qsrc ? queue_find_first_last_to_queue_src(qsrc, wid, cmp, true, true)
		 : queue_find_first_last_to_queue_src(dsrc, wid, cmp, true, true);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_LAST_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);
      vvp_net_t* net = cp->net;
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_find_first_last_to_queue_src(qsrc, wid, cmp, false, false);
      else if (dsrc) dst = queue_find_first_last_to_queue_src(dsrc, wid, cmp, false, false);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_find_first_last_to_queue_src(src, wid, cmp, false, false);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_LAST_PROP_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst =
	    qsrc ? queue_find_first_last_to_queue_src(qsrc, wid, cmp, false, false)
		 : queue_find_first_last_to_queue_src(dsrc, wid, cmp, false, false);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_LAST_INDEX_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);
      vvp_net_t* net = cp->net;
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_find_first_last_to_queue_src(qsrc, wid, cmp, false, true);
      else if (dsrc) dst = queue_find_first_last_to_queue_src(dsrc, wid, cmp, false, true);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_find_first_last_to_queue_src(src, wid, cmp, false, true);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_FIND_LAST_INDEX_PROP_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t cmp = thr->pop_vec4();
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];
      assert(cmp.size() == wid);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst =
	    qsrc ? queue_find_first_last_to_queue_src(qsrc, wid, cmp, false, true)
		 : queue_find_first_last_to_queue_src(dsrc, wid, cmp, false, true);
      thr->push_object(vvp_object_t(dst));
      return true;
}

static void queue_minmax_v_impl(vthread_t thr, vvp_code_t cp, bool want_max,
				bool is_signed)
{
      vvp_net_t* net = cp->net;
      unsigned wid = cp->bit_idx[0];
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_run_min_max_src(qsrc, wid, want_max, is_signed);
      else if (dsrc) dst = queue_run_min_max_src(dsrc, wid, want_max, is_signed);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_run_min_max_src(src, wid, want_max, is_signed);
      }
      thr->push_object(vvp_object_t(dst));
}

static void queue_minmax_obj_v_impl(vthread_t thr, vvp_code_t cp,
				    bool want_max, bool is_signed)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t src_obj;
      thr->pop_object(src_obj);

      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(src_obj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst =
	    qsrc ? queue_run_min_max_src(qsrc, wid, want_max, is_signed)
		 : queue_run_min_max_src(dsrc, wid, want_max, is_signed);
      thr->push_object(vvp_object_t(dst));
}

static bool queue_minmax_prop_v_impl(vthread_t thr, vvp_code_t cp,
				     bool want_max, bool is_signed)
{
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst =
	    qsrc ? queue_run_min_max_src(qsrc, wid, want_max, is_signed)
		 : queue_run_min_max_src(dsrc, wid, want_max, is_signed);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_MIN_V(vthread_t thr, vvp_code_t cp)
{
      queue_minmax_v_impl(thr, cp, false, false);
      return true;
}

bool of_QUEUE_MIN_V_S(vthread_t thr, vvp_code_t cp)
{
      queue_minmax_v_impl(thr, cp, false, true);
      return true;
}

bool of_QUEUE_MIN_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      queue_minmax_obj_v_impl(thr, cp, false, false);
      return true;
}

bool of_QUEUE_MIN_OBJ_V_S(vthread_t thr, vvp_code_t cp)
{
      queue_minmax_obj_v_impl(thr, cp, false, true);
      return true;
}

bool of_QUEUE_MIN_PROP_V(vthread_t thr, vvp_code_t cp)
{
      return queue_minmax_prop_v_impl(thr, cp, false, false);
}

bool of_QUEUE_MIN_PROP_V_S(vthread_t thr, vvp_code_t cp)
{
      return queue_minmax_prop_v_impl(thr, cp, false, true);
}

bool of_QUEUE_MAX_V(vthread_t thr, vvp_code_t cp)
{
      queue_minmax_v_impl(thr, cp, true, false);
      return true;
}

bool of_QUEUE_MAX_V_S(vthread_t thr, vvp_code_t cp)
{
      queue_minmax_v_impl(thr, cp, true, true);
      return true;
}

bool of_QUEUE_MAX_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      queue_minmax_obj_v_impl(thr, cp, true, false);
      return true;
}

bool of_QUEUE_MAX_OBJ_V_S(vthread_t thr, vvp_code_t cp)
{
      queue_minmax_obj_v_impl(thr, cp, true, true);
      return true;
}

bool of_QUEUE_MAX_PROP_V(vthread_t thr, vvp_code_t cp)
{
      return queue_minmax_prop_v_impl(thr, cp, true, false);
}

bool of_QUEUE_MAX_PROP_V_S(vthread_t thr, vvp_code_t cp)
{
      return queue_minmax_prop_v_impl(thr, cp, true, true);
}

bool of_QUEUE_UNIQUE_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t src_obj;
      thr->pop_object(src_obj);

      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(src_obj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst = qsrc ? queue_run_unique_src(qsrc, wid, false)
				 : queue_run_unique_src(dsrc, wid, false);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_UNIQUE_INDEX_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t src_obj;
      thr->pop_object(src_obj);

      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(src_obj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst = qsrc ? queue_run_unique_src(qsrc, wid, true)
				 : queue_run_unique_src(dsrc, wid, true);
      thr->push_object(vvp_object_t(dst));
      return true;
}

/* First-occurrence indices of distinct real or string key values. */
static bool queue_unique_index_obj(vthread_t thr, int key_kind)
{
      vvp_object_t keys_obj;
      thr->pop_object(keys_obj);
      vvp_darray* keys = keys_obj.peek<vvp_darray>();
      std::vector<size_t> idx;
      queue_key_first_indices(keys, 0, key_kind, idx);
      vvp_queue_vec4* dst = new vvp_queue_vec4(32);
      for (size_t k = 0; k < idx.size(); k += 1) {
	    dst->push_back(queue_unique_ulong_to_vec4((unsigned long)idx[k], 32), 0);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_UNIQUE_INDEX_OBJ_R(vthread_t thr, vvp_code_t cp)
{
      (void) cp;
      return queue_unique_index_obj(thr, 1);
}

bool of_QUEUE_UNIQUE_INDEX_OBJ_S(vthread_t thr, vvp_code_t cp)
{
      (void) cp;
      return queue_unique_index_obj(thr, 2);
}

/* %queue/unique/with/v <elem_wid>, <key_wid>
   Group source elements by the with-expression values on the object stack
   and return the first element of each group. */
bool of_QUEUE_UNIQUE_WITH_V(vthread_t thr, vvp_code_t cp)
{
      unsigned elem_wid = cp->bit_idx[0];
      unsigned key_wid = cp->bit_idx[1];
      vvp_object_t keys_obj;
      thr->pop_object(keys_obj);
      vvp_darray* keys = keys_obj.peek<vvp_darray>();
      std::vector<size_t> idx;
      queue_key_first_indices(keys, key_wid, queue_darray_elem_kind(keys), idx);

      vvp_fun_signal_object* os =
	    dynamic_cast<vvp_fun_signal_object*>(cp->net->fun);
      assert(os);
      vvp_object_t top = os->get_object();
      vvp_darray* src = top.peek<vvp_darray>();
      thr->push_object(queue_gather_indices(src, idx, elem_wid,
					    queue_darray_elem_kind(src)));
      return true;
}

/* %queue/unique/with/prop/v <pid>, <elem_wid>, <key_wid>
   Same, for a queue/dynamic-array class property. The class object is
   beneath the key queue on the object stack and is left in place. */
bool of_QUEUE_UNIQUE_WITH_PROP_V(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;
      unsigned elem_wid = cp->bit_idx[0];
      unsigned key_wid = cp->bit_idx[1];
      vvp_object_t keys_obj;
      thr->pop_object(keys_obj);
      vvp_darray* keys = keys_obj.peek<vvp_darray>();
      std::vector<size_t> idx;
      queue_key_first_indices(keys, key_wid, queue_darray_elem_kind(keys), idx);

      vvp_darray* src = 0;
      vvp_object_t& top = thr->peek_object();
      vvp_cobject* cobj = top.peek<vvp_cobject>();
      if (cobj) {
	    vvp_object_t pobj;
	    cobj->get_object(pid, pobj, 0);
	    src = pobj.peek<vvp_darray>();
      }
      thr->push_object(queue_gather_indices(src, idx, elem_wid,
					    queue_darray_elem_kind(src)));
      return true;
}

bool of_QUEUE_UNIQUE_V(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      unsigned wid = cp->bit_idx[0];
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_run_unique_src(qsrc, wid, false);
      else if (dsrc) dst = queue_run_unique_src(dsrc, wid, false);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_run_unique_src(src, wid, false);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_UNIQUE_PROP_V(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst = qsrc ? queue_run_unique_src(qsrc, wid, false)
				 : queue_run_unique_src(dsrc, wid, false);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_UNIQUE_INDEX_V(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;
      unsigned wid = cp->bit_idx[0];
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_queue_vec4* dst;
      if (qsrc) dst = queue_run_unique_src(qsrc, wid, true);
      else if (dsrc) dst = queue_run_unique_src(dsrc, wid, true);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    dst = queue_run_unique_src(src, wid, true);
      }
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_QUEUE_UNIQUE_INDEX_PROP_V(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_queue_vec4* dst = qsrc ? queue_run_unique_src(qsrc, wid, true)
				 : queue_run_unique_src(dsrc, wid, true);
      thr->push_object(vvp_object_t(dst));
      return true;
}

bool of_PROP_QUEUE_SIZE(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
	/* Real and string queues are not vvp_queue_vec4, so use the
	   common vvp_darray base class to get the size. */
      const vvp_darray* darray = qobj.peek<vvp_darray>();

      size_t sz = darray ? darray->get_size() : 0;

      vvp_vector4_t val(32, BIT4_0);
      unsigned long ul = sz;
      for (unsigned idx = 0; idx < 32; idx++) {
	    if (ul & 1UL) {
		  val.set_bit(idx, BIT4_1);
	    } else {
		  val.set_bit(idx, BIT4_0);
	    }
	    ul >>= 1;
      }
      thr->push_vec4(val);
      return true;
}

bool of_QUEUE_SIZE(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t* net = cp->net;
      vvp_fun_signal_object* obj =
	    dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);
      vvp_object_t top = obj->get_object();
      const vvp_darray* src = top.peek<vvp_darray>();
      size_t sz = src ? src->get_size() : 0;

      vvp_vector4_t val(32, BIT4_0);
      unsigned long ul = sz;
      for (unsigned idx = 0; idx < 32; idx++) {
	    if (ul & 1UL) {
		  val.set_bit(idx, BIT4_1);
	    } else {
		  val.set_bit(idx, BIT4_0);
	    }
	    ul >>= 1;
      }
      thr->push_vec4(val);
      return true;
}

/* Read one element for the type-agnostic %queue/word. real/string sources
   push their native stack type; vec4 sources keep the original path. */
static void queue_word_real(vthread_t thr, vvp_darray* src, int64_t adr)
{
      double out = 0.0;
      if (thr->flags[4] != BIT4_1 && adr >= 0 && (size_t)adr < src->get_size())
	    src->get_word((unsigned)adr, out);
      thr->push_real(out);
}

static void queue_word_string(vthread_t thr, vvp_darray* src, int64_t adr)
{
      string out;
      if (thr->flags[4] != BIT4_1 && adr >= 0 && (size_t)adr < src->get_size())
	    src->get_word((unsigned)adr, out);
      thr->push_str(out);
}

bool of_QUEUE_WORD(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      unsigned ix_reg = cp->bit_idx[1];
      int64_t adr = thr->words[ix_reg].w_int;
      vvp_net_t* net = cp->net;
      vvp_fun_signal_object* obj = dynamic_cast<vvp_fun_signal_object*>(net->fun);
      assert(obj);
      vvp_object_t top = obj->get_object();
      if (vvp_darray* da = top.peek<vvp_darray>()) {
	    if (dynamic_cast<vvp_queue_real*>(da) || dynamic_cast<vvp_darray_real*>(da)) {
		  queue_word_real(thr, da, adr);
		  return true;
	    }
	    if (dynamic_cast<vvp_queue_string*>(da) || dynamic_cast<vvp_darray_string*>(da)) {
		  queue_word_string(thr, da, adr);
		  return true;
	    }
      }
      if (thr->flags[4] == BIT4_1) {
	    thr->push_vec4(vvp_vector4_t(wid));
	    return true;
      }
      if (adr < 0) {
	    thr->push_vec4(vvp_vector4_t(wid));
	    return true;
      }
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, net, qsrc, dsrc);
      vvp_vector4_t out(wid);
      if (qsrc) {
	    if ((size_t)adr >= qsrc->get_size()) {
		  thr->push_vec4(out);
		  return true;
	    }
	    qsrc->get_word((unsigned)adr, out);
      } else if (dsrc) {
	    if ((size_t)adr >= dsrc->get_size()) {
		  thr->push_vec4(out);
		  return true;
	    }
	    dsrc->get_word((unsigned)adr, out);
      } else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_vec4>(thr, net);
	    vvp_queue_vec4* src = dynamic_cast<vvp_queue_vec4*>(src_q);
	    if (!src || (size_t)adr >= src->get_size()) {
		  thr->push_vec4(out);
		  return true;
	    }
	    src->get_word((unsigned)adr, out);
      }
      thr->push_vec4(out);
      return true;
}

bool of_QUEUE_WORD_PROP(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;
      unsigned wid = cp->bit_idx[0];
      unsigned ix_reg = cp->bit_idx[1];
      int64_t adr = thr->words[ix_reg].w_int;

      vvp_object_t saved_top;
      bool popped_top = false;
      vvp_object_t& top = thr->peek_object();
      vvp_cobject*cobj = top.peek<vvp_cobject>();
      if (cobj == 0) {
	    // Array-locator with(property) keeps an accumulator queue on top.
	    // Temporarily pop it to access the class object beneath.
	    thr->pop_object(saved_top);
	    popped_top = true;
	    vvp_object_t& below = thr->peek_object();
	    cobj = below.peek<vvp_cobject>();
      }
      if (cobj == 0) {
	    if (popped_top) thr->push_object(saved_top);
	    thr->push_vec4(vvp_vector4_t(wid));
	    return true;
      }

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      if (vvp_darray* da = qobj.peek<vvp_darray>()) {
	    if (dynamic_cast<vvp_queue_real*>(da) || dynamic_cast<vvp_darray_real*>(da)) {
		  queue_word_real(thr, da, adr);
		  if (popped_top) thr->push_object(saved_top);
		  return true;
	    }
	    if (dynamic_cast<vvp_queue_string*>(da) || dynamic_cast<vvp_darray_string*>(da)) {
		  queue_word_string(thr, da, adr);
		  if (popped_top) thr->push_object(saved_top);
		  return true;
	    }
      }
      if (thr->flags[4] == BIT4_1 || adr < 0) {
	    if (popped_top) thr->push_object(saved_top);
	    thr->push_vec4(vvp_vector4_t(wid));
	    return true;
      }
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_object(qobj, wid, qsrc, dsrc);
      vvp_vector4_t out(wid);
      if (qsrc) {
	    if ((size_t)adr >= qsrc->get_size()) {
		  thr->push_vec4(out);
		  if (popped_top) thr->push_object(saved_top);
		  return true;
	    }
	    qsrc->get_word((unsigned)adr, out);
      } else if (dsrc) {
	    if ((size_t)adr >= dsrc->get_size()) {
		  thr->push_vec4(out);
		  if (popped_top) thr->push_object(saved_top);
		  return true;
	    }
	    dsrc->get_word((unsigned)adr, out);
      } else {
	    thr->push_vec4(out);
	    if (popped_top) thr->push_object(saved_top);
	    return true;
      }
      if (popped_top) thr->push_object(saved_top);
      thr->push_vec4(out);
      return true;
}

bool of_CMPIX_LTU(vthread_t thr, vvp_code_t cp)
{
      unsigned a = cp->number;
      unsigned b = cp->bit_idx[0];
      if (thr->words[a].w_uint < thr->words[b].w_uint) {
	    thr->flags[4] = BIT4_1;
      } else {
	    thr->flags[4] = BIT4_0;
      }
      return true;
}

bool of_CMPIX_SLT0(vthread_t thr, vvp_code_t cp)
{
      unsigned r = cp->number;
      thr->flags[4] = (thr->words[r].w_int < 0) ? BIT4_1 : BIT4_0;
      return true;
}

bool of_PUSH_IX_VEC4(vthread_t thr, vvp_code_t cp)
{
      unsigned ix = cp->number;
      unsigned wid = cp->bit_idx[0];
      unsigned sgn = cp->bit_idx[1];
      uint32_t ubits;
      if (sgn) {
	    int32_t sv = (int32_t)thr->words[ix].w_int;
	    ubits = (uint32_t)sv;
      } else {
	    ubits = (uint32_t)thr->words[ix].w_uint;
      }
      if (wid > 32) wid = 32;
      vvp_vector4_t tmp(wid, BIT4_0);
      for (unsigned idx = 0; idx < wid; idx++) {
	    if (ubits & 1u) {
		  tmp.set_bit(idx, BIT4_1);
	    } else {
		  tmp.set_bit(idx, BIT4_0);
	    }
	    ubits >>= 1;
      }
      thr->push_vec4(tmp);
      return true;
}

/* The width applies to vec4 queues only. */
static vvp_queue* new_empty_queue(const char*type, unsigned wid)
{
      if (type && strcmp(type, "real") == 0)
	    return new vvp_queue_real();
      if (type && strcmp(type, "string") == 0)
	    return new vvp_queue_string();
      if (type && strcmp(type, "object") == 0)
	    return new vvp_queue_object();
      return new vvp_queue_vec4(wid);
}

bool of_QUEUE_NEW_EMPTY(vthread_t thr, vvp_code_t cp)
{
      thr->push_object(vvp_object_t(new_empty_queue(cp->text, cp->bit_idx[0])));
      return true;
}

/* %queue/copy <wid>, <max-size>, <type>
   Replace the source on the stack with a private queue of the target type. */
bool of_QUEUE_COPY(vthread_t thr, vvp_code_t cp)
{
      vvp_object_t src;
      thr->pop_object(src);
      vvp_queue*queue = new_empty_queue(cp->text, cp->bit_idx[0]);
      if (!src.test_nil())
	    queue->copy_elems(src, cp->bit_idx[1]);
      thr->push_object(vvp_object_t(queue));
      return true;
}

/* Append the top value to the queue object on the object stack. The element
   type is taken from the queue itself, so one opcode serves vec4/real/string. */
bool of_QUEUE_APPEND_WORD(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t& qobj = thr->peek_object();
      if (vvp_queue_vec4* q = qobj.peek<vvp_queue_vec4>()) {
	    vvp_vector4_t elem = thr->pop_vec4();
	    assert(elem.size() == wid);
	    q->push_back(elem, 0);
      } else if (vvp_queue_real* qr = qobj.peek<vvp_queue_real>()) {
	    qr->push_back(thr->pop_real(), 0);
      } else if (vvp_queue_string* qs = qobj.peek<vvp_queue_string>()) {
	    qs->push_back(thr->pop_str(), 0);
      } else {
	    assert(0);
      }
      return true;
}

template <typename ELEM, class QTYPE>
static void append_elements(QTYPE*queue, vvp_darray*src)
{
      size_t count = src->get_size();
      for (size_t idx = 0 ; idx < count ; idx += 1) {
	    ELEM value;
	    src->get_word(idx, value);
	    queue->push_back(value, 0);
      }
}

/* %queue/append_obj
   Pop a queue or dynamic array (or null) from the object stack and append
   its elements to the queue that is then on the top of the object stack. */
bool of_QUEUE_APPEND_OBJ(vthread_t thr, vvp_code_t)
{
      vvp_object_t src;
      thr->pop_object(src);
      vvp_darray*src_array = src.peek<vvp_darray>();
      if (!src_array)
	    return true;

      vvp_object_t& qobj = thr->peek_object();
      if (vvp_queue_vec4*q = qobj.peek<vvp_queue_vec4>())
	    append_elements<vvp_vector4_t>(q, src_array);
      else if (vvp_queue_real*qr = qobj.peek<vvp_queue_real>())
	    append_elements<double>(qr, src_array);
      else if (vvp_queue_string*qs = qobj.peek<vvp_queue_string>())
	    append_elements<string>(qs, src_array);
      else
	    assert(0);
      return true;
}

bool of_DELETE_PROP_ELEM(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      int64_t idx_val = thr->words[3].w_int;
      if (thr->flags[4] == BIT4_1) {
	    cerr << thr->get_fileline()
	         << "Warning: skipping queue delete() with undefined index."
	         << endl;
	    return true;
      }
      if (idx_val < 0) {
	    cerr << thr->get_fileline()
	         << "Warning: skipping queue delete() with negative index."
	         << endl;
	    return true;
      }
      size_t idx = idx_val;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t qobj;
      cobj->get_object(pid, qobj, 0);
      vvp_queue* queue = qobj.peek<vvp_queue>();
      if (queue == 0) {
	    cerr << thr->get_fileline()
	         << "Warning: skipping delete(" << idx
	         << ") on empty queue." << endl;
      } else {
	    size_t size = queue->get_size();
	    if (idx >= size) {
		  cerr << thr->get_fileline()
		       << "Warning: skipping out of range delete(" << idx
		       << ") on queue of size " << size << "." << endl;
	    } else {
		  queue->erase(idx);
	    }
      }

      return true;
}

bool of_DELETE_PROP_OBJ(vthread_t thr, vvp_code_t cp)
{
      size_t pid = cp->number;

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      cobj->set_object(pid, vvp_object_t(), 0);

      return true;
}

template <typename ELEM, class QTYPE>
static bool store_qb(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
      ELEM value;
      vvp_net_t*net = cp->net;
      unsigned max_size = thr->words[cp->bit_idx[0]].w_int;
      pop_value(thr, value, wid); // Pop the value to store.

      vvp_queue*queue = get_queue_object<QTYPE>(thr, net);
      assert(queue);
      queue->push_back(value, max_size);
      return true;
}

/*
 * %store/qb/r <var-label>, <max-idx>
 */
bool of_STORE_QB_R(vthread_t thr, vvp_code_t cp)
{
      return store_qb<double, vvp_queue_real>(thr, cp);
}

/*
 * %store/qb/str <var-label>, <max-idx>
 */
bool of_STORE_QB_STR(vthread_t thr, vvp_code_t cp)
{
      return store_qb<string, vvp_queue_string>(thr, cp);
}

/*
 * %store/qb/obj <var-label>, <max-idx>
 */
bool of_STORE_QB_OBJ(vthread_t thr, vvp_code_t cp)
{
      return store_qb<vvp_object_t, vvp_queue_object>(thr, cp);
}

/*
 * %store/qb/v <var-label>, <max-idx>, <wid>
 */
bool of_STORE_QB_V(vthread_t thr, vvp_code_t cp)
{
      return store_qb<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

template <typename ELEM>
static void store_qdar_word(vthread_t thr, vvp_queue*queue, unsigned max_size,
			    ELEM&value)
{
      int64_t idx = thr->words[3].w_int;

      if (idx < 0) {
	    cerr << thr->get_fileline()
	         << "Warning: cannot assign to a negative "
	         << get_queue_type(value)
	         << " index (" << idx << "). ";
	    print_queue_value(value);
	    cerr << " was not added." << endl;
      } else if (thr->flags[4] != BIT4_0) {
	    cerr << thr->get_fileline()
	         << "Warning: cannot assign to an undefined "
	         << get_queue_type(value) << " index. ";
	    print_queue_value(value);
	    cerr << " was not added." << endl;
      } else {
	    queue->set_word_max(idx, value, max_size);
      }
}

template <typename ELEM, class QTYPE>
static bool store_qdar(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
      ELEM value;
      vvp_net_t*net = cp->net;
      pop_value(thr, value, wid); // Pop the value to store.

      vvp_queue*queue = get_queue_object<QTYPE>(thr, net);
      assert(queue);
      store_qdar_word(thr, queue, thr->words[cp->bit_idx[0]].w_int, value);
      return true;
}

/*
 * %store/qdar/r <var>, idx
 */
bool of_STORE_QDAR_R(vthread_t thr, vvp_code_t cp)
{
      return store_qdar<double, vvp_queue_real>(thr, cp);
}

/*
 * %store/qdar/str <var>, idx
 */
bool of_STORE_QDAR_STR(vthread_t thr, vvp_code_t cp)
{
      return store_qdar<string, vvp_queue_string>(thr, cp);
}

/*
 * %store/qdar/obj <var>, idx
 */
bool of_STORE_QDAR_OBJ(vthread_t thr, vvp_code_t cp)
{
      return store_qdar<vvp_object_t, vvp_queue_object>(thr, cp);
}

/*
 * %store/qdar/v <var>, idx
 */
bool of_STORE_QDAR_V(vthread_t thr, vvp_code_t cp)
{
      return store_qdar<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

template <typename ELEM, class QTYPE>
static bool store_prop_qdar(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
      size_t pid = cp->number;
      ELEM value;
      pop_value(thr, value, wid); // Pop the value to store.

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      QTYPE*queue = get_queue_prop<QTYPE>(cobj, pid, wid);
      store_qdar_word(thr, queue, thr->words[cp->bit_idx[0]].w_int, value);
      return true;
}

/*
 * %store/prop/qdar/r <pid>, idx
 * %store/prop/qdar/str <pid>, idx
 * %store/prop/qdar/v <pid>, idx, wid
 *   Indexed write of a queue class property; object on the object stack,
 *   element index in words[3]. An index at the end of the queue appends.
 */
bool of_STORE_PROP_QDAR_R(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qdar<double, vvp_queue_real>(thr, cp);
}

bool of_STORE_PROP_QDAR_STR(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qdar<string, vvp_queue_string>(thr, cp);
}

bool of_STORE_PROP_QDAR_V(vthread_t thr, vvp_code_t cp)
{
      return store_prop_qdar<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

template <typename ELEM, class QTYPE>
static bool store_qf(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
      ELEM value;
      vvp_net_t*net = cp->net;
      unsigned max_size = thr->words[cp->bit_idx[0]].w_int;
      pop_value(thr, value, wid); // Pop the value to store.

      vvp_queue*queue = get_queue_object<QTYPE>(thr, net);
      assert(queue);
      queue->push_front(value, max_size);
      return true;
}
/*
 * %store/qf/r <var-label>, <max-idx>
 */
bool of_STORE_QF_R(vthread_t thr, vvp_code_t cp)
{
      return store_qf<double, vvp_queue_real>(thr, cp);
}

/*
 * %store/qf/str <var-label>, <max-idx>
 */
bool of_STORE_QF_STR(vthread_t thr, vvp_code_t cp)
{
      return store_qf<string, vvp_queue_string>(thr, cp);
}

/*
 * %store/qf/obj <var-label>, <max-idx>
 */
bool of_STORE_QF_OBJ(vthread_t thr, vvp_code_t cp)
{
      return store_qf<vvp_object_t, vvp_queue_object>(thr, cp);
}

/*
 * %store/qb/v <var-label>, <max-idx>, <wid>
 */
bool of_STORE_QF_V(vthread_t thr, vvp_code_t cp)
{
      return store_qf<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

template <typename ELEM, class QTYPE>
static bool store_qobj(vthread_t thr, vvp_code_t cp, unsigned wid=0)
{
// FIXME: Can we actually use wid here?
      (void)wid;
      vvp_net_t*net = cp->net;

      vvp_queue*queue = get_queue_object<QTYPE>(thr, net);
      assert(queue);

      vvp_object_t src;
      thr->pop_object(src);

        // If it is null just clear the queue
      if (src.test_nil())
	    queue->erase_tail(0);
      else {
	    unsigned max_size = thr->words[cp->bit_idx[0]].w_int;
	    queue->copy_elems(src, max_size);
      }

      return true;
}

bool of_STORE_QOBJ_R(vthread_t thr, vvp_code_t cp)
{
      return store_qobj<double, vvp_queue_real>(thr, cp);
}

bool of_STORE_QOBJ_STR(vthread_t thr, vvp_code_t cp)
{
      return store_qobj<string, vvp_queue_string>(thr, cp);
}

bool of_STORE_QOBJ_OBJ(vthread_t thr, vvp_code_t cp)
{
      return store_qobj<vvp_object_t, vvp_queue_object>(thr, cp);
}

bool of_STORE_QOBJ_V(vthread_t thr, vvp_code_t cp)
{
      return store_qobj<vvp_vector4_t, vvp_queue_vec4>(thr, cp, cp->bit_idx[1]);
}

static void vvp_send(vthread_t thr, vvp_net_ptr_t ptr, const double&val)
{
      vvp_send_real(ptr, val, thr->wt_context);
}

static void vvp_send(vthread_t thr, vvp_net_ptr_t ptr, const string&val)
{
      vvp_send_string(ptr, val, thr->wt_context);
}

template <typename ELEM>
static bool store(vthread_t thr, vvp_code_t cp)
{
      ELEM val;
      pop_value(thr, val, 0);
	/* set the value into port 0 of the destination. */
      vvp_net_ptr_t ptr (cp->net, 0);
      vvp_send(thr, ptr, val);
      return true;
}

bool of_STORE_REAL(vthread_t thr, vvp_code_t cp)
{
      return store<double>(thr, cp);
}

template <typename ELEM>
static bool storea(vthread_t thr, vvp_code_t cp)
{
      unsigned idx = cp->bit_idx[0];
      ELEM val;
      pop_value(thr, val, 0);

      if (thr->flags[4] != BIT4_1) {
	    unsigned adr = thr->words[idx].w_int;
	    cp->array->set_word(adr, val);
      }

      return true;
}

/*
 * %store/reala <var-label> <index>
 */
bool of_STORE_REALA(vthread_t thr, vvp_code_t cp)
{
      return storea<double>(thr, cp);
}

bool of_STORE_STR(vthread_t thr, vvp_code_t cp)
{
      return store<string>(thr, cp);
}

/*
 * %store/stra <array-label> <index>
 */
bool of_STORE_STRA(vthread_t thr, vvp_code_t cp)
{
      return storea<string>(thr, cp);
}

/*
 * %store/vec4 <var-label>, <offset>, <wid>
 *
 * <offset> is the index register that contains the base offset into
 * the destination. If zero, the offset of 0 is used instead of index
 * register zero. The offset value is SIGNED, and can be negative.
 *
 * <wid> is the actual width, an unsigned number.
 *
 * This function tests flag bit 4. If that flag is set, and <offset>
 * is an actual index register (not zero) then this assumes that the
 * calculation of the <offset> contents failed, and the store is
 * aborted.
 *
 * NOTE: This instruction may loose the <wid> argument because it is
 * not consistent with the %store/vec4/<etc> instructions which have
 * no <wid>.
 */
bool of_STORE_VEC4(vthread_t thr, vvp_code_t cp)
{
      vvp_net_ptr_t ptr(cp->net, 0);
      const vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (cp->net->fil);
      unsigned off_index = cp->bit_idx[0];
      unsigned int wid = cp->bit_idx[1];

      int64_t off = off_index ? thr->words[off_index].w_int : 0;
      unsigned int sig_value_size = sig->value_size();

      vvp_vector4_t&val = thr->peek_vec4();
      unsigned val_size = val.size();

      if (val_size < wid) {
	    cerr << thr->get_fileline()
	         << "XXXX Internal error: val.size()=" << val_size
		 << ", expecting >= " << wid << endl;
      }
      assert(val_size >= wid);
      if (val_size > wid) {
	    val.resize(wid);
      }

	// If there is a problem loading the index register, flags-4
	// will be set to 1, and we know here to skip the actual assignment.
      if (off_index!=0 && thr->flags[4] == BIT4_1) {
	    thr->pop_vec4(1);
	    return true;
      }

      if (!resize_rval_vec(val, off, sig_value_size)) {
	    thr->pop_vec4(1);
	    return true;
      }

      if (off == 0 && val.size() == sig_value_size)
	    vvp_send_vec4(ptr, val, thr->wt_context);
      else
	    vvp_send_vec4_pv(ptr, val, off, sig_value_size, thr->wt_context);

      thr->pop_vec4(1);
      return true;
}

/*
 * %store/vec4a <var-label>, <addr>, <offset>
 */
bool of_STORE_VEC4A(vthread_t thr, vvp_code_t cp)
{
      unsigned adr_index = cp->bit_idx[0];
      unsigned off_index = cp->bit_idx[1];

      long adr = adr_index? thr->words[adr_index].w_int : 0;
      int64_t off = off_index ? thr->words[off_index].w_int : 0;

	// Suppress action if flags-4 is true.
      if (thr->flags[4] == BIT4_1) {
	    thr->pop_vec4(1);
	    return true;
      }

      vvp_vector4_t &value = thr->peek_vec4();

      if (!resize_rval_vec(value, off, cp->array->get_word_size())) {
	    thr->pop_vec4(1);
	    return true;
      }

      cp->array->set_word(adr, off, value);

      thr->pop_vec4(1);
      return true;
}

/*
 * %sub
 *   pop r;
 *   pop l;
 *   push l-r;
 */
bool of_SUB(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t r = thr->pop_vec4();
      vvp_vector4_t&l = thr->peek_vec4();

      l.sub(r);
      return true;
}

/*
 * %subi <vala>, <valb>, <wid>
 *
 * Pop1 operand, get the other operand from the arguments, and push
 * the result.
 */
bool of_SUBI(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->number;

      vvp_vector4_t&l = thr->peek_vec4();

	// I expect that most of the bits of an immediate value are
	// going to be zero, so start the result vector with all zero
	// bits. Then we only need to replace the bits that are different.
      vvp_vector4_t r (wid, BIT4_0);
      get_immediate_rval (cp, r);

      l.sub(r);

      return true;

}

bool of_SUB_WR(vthread_t thr, vvp_code_t)
{
      double r = thr->pop_real();
      double l = thr->pop_real();
      thr->push_real(l - r);
      return true;
}

/*
 * %substr <first>, <last>
 * Pop a string, take the substring (SystemVerilog style), and return
 * the result to the stack. This opcode actually works by editing the
 * string in place.
 */
bool of_SUBSTR(vthread_t thr, vvp_code_t cp)
{
      int32_t first = thr->words[cp->bit_idx[0]].w_int;
      int32_t last = thr->words[cp->bit_idx[1]].w_int;
      // FIXME: if either index has an undefined value we should return ""
      string&val = thr->peek_str(0);

      if (first < 0 || last < first || last >= (int32_t)val.size() ||
          (thr->flags[4] == BIT4_1)) {
	    val = string("");
	    return true;
      }

      val = val.substr(first, last-first+1);
      return true;
}

/*
 * %substr/vec4 <index>, <wid>
 */
bool of_SUBSTR_VEC4(vthread_t thr, vvp_code_t cp)
{
      unsigned sel_idx = cp->bit_idx[0];
      unsigned wid = cp->bit_idx[1];

      int32_t sel = thr->words[sel_idx].w_int;
      const string&val = thr->peek_str(0);

      assert(wid%8 == 0);

      if ((sel < 0) || (sel >= (int32_t)val.size()) ||
          (thr->flags[4] == BIT4_1)) {
	    vvp_vector4_t res (wid, BIT4_0);
	    thr->push_vec4(res);
	    return true;
      }

      vvp_vector4_t res (wid, BIT4_0);

      assert(wid==8);
      unsigned char tmp = val[sel];
      for (int idx = 0 ; idx < 8 ; idx += 1) {
	    if (tmp & (1<<idx)) res.set_bit(idx, BIT4_1);
      }

      thr->push_vec4(res);
      return true;
}

/*
 * %swctx/rd
 */
bool of_SWCTX_RD(vthread_t thr, vvp_code_t)
{
      if (thr->rd_context == thr->wt_context) {
	    assert(!thr->owned_contexts.empty());
	    thr->rd_context = thr->owned_contexts.back().second;
      } else {
	    thr->rd_context = thr->wt_context;
      }
      return true;
}

bool of_FILE_LINE(vthread_t thr, vvp_code_t cp)
{
      vpiHandle handle = cp->handle;

	/* When it is available, keep the file/line information in the
	   thread for error/warning messages. */
      thr->set_fileline(vpi_get_str(vpiFile, handle),
                        vpi_get(vpiLineNo, handle));

      if (show_file_line)
	    cerr << thr->get_fileline()
	         << vpi_get_str(_vpiDescription, handle) << endl;

      return true;
}

/*
 * %test_nul <var-label>;
 * Test if the object at the specified variable is nil. If so, write
 * "1" into flags[4], otherwise write "0" into flags[4].
 */
bool of_TEST_NUL(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t*net = cp->net;

      assert(net);
      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*> (net->fun);
      assert(obj);

      if (obj->get_object().test_nil())
	    thr->flags[4] = BIT4_1;
      else
	    thr->flags[4] = BIT4_0;

      return true;
}

bool of_TEST_NUL_A(vthread_t thr, vvp_code_t cp)
{
      unsigned idx = cp->bit_idx[0];
      unsigned adr = thr->words[idx].w_int;
      vvp_object_t word;

	/* If the address is undefined, return true. */
      if (thr->flags[4] == BIT4_1) {
	    return true;
      }

      cp->array->get_word_obj(adr, word);
      if (word.test_nil())
	    thr->flags[4] = BIT4_1;
      else
	    thr->flags[4] = BIT4_0;

      return true;
}

bool of_TEST_NUL_OBJ(vthread_t thr, vvp_code_t)
{
      if (thr->peek_object().test_nil())
	    thr->flags[4] = BIT4_1;
      else
	    thr->flags[4] = BIT4_0;
      return true;
}

/*
 * %test_nul/prop <pid>, <idx>
 */
bool of_TEST_NUL_PROP(vthread_t thr, vvp_code_t cp)
{
      unsigned pid = cp->number;
      size_t idx = property_object_index(thr, cp->bit_idx[0]);

      vvp_cobject*cobj = peek_cobject(thr);
      if (cobj == 0) return false;

      vvp_object_t val;
      cobj->get_object(pid, val, idx);

      if (val.test_nil())
	    thr->flags[4] = BIT4_1;
      else
	    thr->flags[4] = BIT4_0;

      return true;
}

/* and() reduction returns the scalar sum (Verilog-style bitwise-AND per word). */
template <class SRC>
static vvp_vector4_t uparr_and_words_src(SRC* src, unsigned wid)
{
      if (!src) return vvp_vector4_t(wid, BIT4_X);
      vvp_vector4_t res(wid, BIT4_1);
      for (size_t i = 0; i < src->get_size(); i += 1) {
	    vvp_vector4_t vi(wid);
	    src->get_word(i, vi);
	    res &= vi;
      }
      return res;
}

/* or() reduction returns the scalar sum (Verilog-style bitwise-AND per word). */
template <class SRC>
static vvp_vector4_t uparr_or_words_src(SRC* src, unsigned wid)
{
      if (!src) return vvp_vector4_t(wid, BIT4_X);
      vvp_vector4_t res(wid, BIT4_0);
      for (size_t i = 0; i < src->get_size(); i += 1) {
	    vvp_vector4_t vi(wid);
	    src->get_word(i, vi);
	    res |= vi;
      }
      return res;
}

/* real product() reduction returns the scalar sum */
template <class SRC>
static double uparr_product_words_src_real(SRC* src)
{
      if (!src) return 0.0;
      double acc = 1.0;
      for (size_t i = 0; i < src->get_size(); i += 1) {
	    double vi;
	    src->get_word(i, vi);
	    acc *= vi;
      }
      return acc;
}

bool of_UPARR_PRODUCT_REAL(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t* net = cp->net;
      vvp_queue_real* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_real_from_net(thr, net, qsrc, dsrc);
      double sum;
      if (qsrc) sum = uparr_product_words_src_real(qsrc);
      else if (dsrc) sum = uparr_product_words_src_real(dsrc);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_real>(thr, net);
	    vvp_queue_real* src = dynamic_cast<vvp_queue_real*>(src_q);
	    sum = uparr_product_words_src_real(src);
      }
      thr->push_real(sum);
      return true;
}

bool of_UPARR_PRODUCT_OBJ_REAL(vthread_t thr, vvp_code_t)
{
      vvp_object_t src;
      thr->pop_object(src);
      vvp_queue_real* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_real_from_object(src, qsrc, dsrc);
      double product = qsrc ? uparr_product_words_src_real(qsrc)
			    : uparr_product_words_src_real(dsrc);
      thr->push_real(product);
      return true;
}

/* product() reduction returns the scalar product (Verilog-style multiplication per word). */
template <class SRC>
static vvp_vector4_t uparr_product_words_src(SRC* src, unsigned wid)
{
      if (!src) return vvp_vector4_t(wid, BIT4_X);
      vvp_vector4_t acc = queue_unique_ulong_to_vec4(1UL, wid);
      for (size_t i = 0; i < src->get_size(); i += 1) {
	    vvp_vector4_t vi(wid);
	    src->get_word(i, vi);
	    acc.mul(vi);
      }
      return acc;
}

/* real sum() reduction returns the scalar sum */
template <class SRC>
static double uparr_sum_words_src_real(SRC* src)
{
      double acc = 0.0;
      if (!src) return acc;
      for (size_t i = 0; i < src->get_size(); i += 1) {
	    double vi;
	    src->get_word(i, vi);
	    acc += vi;
      }
      return acc;
}

bool of_UPARR_SUM_REAL(vthread_t thr, vvp_code_t cp)
{
      vvp_net_t* net = cp->net;
      vvp_queue_real* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_real_from_net(thr, net, qsrc, dsrc);
      double sum;
      if (qsrc) sum = uparr_sum_words_src_real(qsrc);
      else if (dsrc) sum = uparr_sum_words_src_real(dsrc);
      else {
	    vvp_queue* src_q = get_queue_object<vvp_queue_real>(thr, net);
	    vvp_queue_real* src = dynamic_cast<vvp_queue_real*>(src_q);
	    sum = uparr_sum_words_src_real(src);
      }
      thr->push_real(sum);
      return true;
}

bool of_UPARR_SUM_OBJ_REAL(vthread_t thr, vvp_code_t)
{
      vvp_object_t src;
      thr->pop_object(src);
      vvp_queue_real* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_real_from_object(src, qsrc, dsrc);
      double sum = qsrc ? uparr_sum_words_src_real(qsrc)
			: uparr_sum_words_src_real(dsrc);
      thr->push_real(sum);
      return true;
}

/* sum() reduction returns the scalar sum (Verilog-style addition per word). */
template <class SRC>
static vvp_vector4_t uparr_sum_words_src(SRC* src, unsigned wid)
{
      if (!src) return vvp_vector4_t(wid, BIT4_X);
      vvp_vector4_t acc(wid, BIT4_0);
      for (size_t i = 0; i < src->get_size(); i += 1) {
	    vvp_vector4_t vi(wid);
	    src->get_word(i, vi);
	    acc.add(vi);
      }
      return acc;
}

/* xor() reduction returns the scalar sum (Verilog-style bitwise-XOR per word). */
template <class SRC>
static vvp_vector4_t uparr_xor_words_src(SRC* src, unsigned wid)
{
      if (!src) return vvp_vector4_t(wid, BIT4_X);
      vvp_vector4_t res(wid, BIT4_0);
      for (size_t i = 0; i < src->get_size(); i += 1) {
	    vvp_vector4_t vi(wid);
	    src->get_word(i, vi);
	    res ^= vi;
      }
      return res;
}

bool of_UPARR_LOAD_NET(vthread_t thr, vvp_code_t cp)
{
      vvp_queue_vec4* qsrc = 0;
      vvp_darray* dsrc = 0;
      get_queue_or_darray_vec4_from_net(thr, cp->net, qsrc, dsrc);

      if (qsrc)
	    thr->push_object(vvp_object_t(qsrc));
      else if (dsrc)
	    thr->push_object(vvp_object_t(dsrc));
      else
	    thr->push_object(vvp_object_t());
      return true;
}

static void uparr_pop_vec4_source(vthread_t thr, vvp_object_t& src,
				  unsigned wid,
				  vvp_queue_vec4*& qsrc,
				  vvp_darray*& dsrc)
{
      thr->pop_object(src);
      qsrc = 0;
      dsrc = 0;
      get_queue_or_darray_vec4_from_object(src, wid, qsrc, dsrc);
}

bool of_UPARR_SUM_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t src;
      vvp_queue_vec4* qsrc;
      vvp_darray* dsrc;
      uparr_pop_vec4_source(thr, src, wid, qsrc, dsrc);
      vvp_vector4_t res = qsrc ? uparr_sum_words_src(qsrc, wid)
			       : uparr_sum_words_src(dsrc, wid);
      thr->push_vec4(res);
      return true;
}

bool of_UPARR_PRODUCT_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t src;
      vvp_queue_vec4* qsrc;
      vvp_darray* dsrc;
      uparr_pop_vec4_source(thr, src, wid, qsrc, dsrc);
      vvp_vector4_t res = qsrc ? uparr_product_words_src(qsrc, wid)
			       : uparr_product_words_src(dsrc, wid);
      thr->push_vec4(res);
      return true;
}

bool of_UPARR_AND_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t src;
      vvp_queue_vec4* qsrc;
      vvp_darray* dsrc;
      uparr_pop_vec4_source(thr, src, wid, qsrc, dsrc);
      vvp_vector4_t res = qsrc ? uparr_and_words_src(qsrc, wid)
			       : uparr_and_words_src(dsrc, wid);
      thr->push_vec4(res);
      return true;
}

bool of_UPARR_OR_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t src;
      vvp_queue_vec4* qsrc;
      vvp_darray* dsrc;
      uparr_pop_vec4_source(thr, src, wid, qsrc, dsrc);
      vvp_vector4_t res = qsrc ? uparr_or_words_src(qsrc, wid)
			       : uparr_or_words_src(dsrc, wid);
      thr->push_vec4(res);
      return true;
}

bool of_UPARR_XOR_OBJ_V(vthread_t thr, vvp_code_t cp)
{
      unsigned wid = cp->bit_idx[0];
      vvp_object_t src;
      vvp_queue_vec4* qsrc;
      vvp_darray* dsrc;
      uparr_pop_vec4_source(thr, src, wid, qsrc, dsrc);
      vvp_vector4_t res = qsrc ? uparr_xor_words_src(qsrc, wid)
			       : uparr_xor_words_src(dsrc, wid);
      thr->push_vec4(res);
      return true;
}

bool of_VPI_CALL(vthread_t thr, vvp_code_t cp)
{
      vpip_execute_vpi_call(thr, cp->handle);

      if (schedule_stopped()) {
	    if (! schedule_finished())
		  schedule_vthread(thr, 0, false);

	    return false;
      }

      return schedule_finished()? false : true;
}

/* %wait <label>;
 * Implement the wait by locating the vvp_net_T for the event, and
 * adding this thread to the threads list for the event. The some
 * argument is the  reference to the functor to wait for. This must be
 * an event object of some sort.
 */
bool of_WAIT(vthread_t thr, vvp_code_t cp)
{
      assert(! thr->i_am_in_function);
      assert(! thr->waiting_for_event);
      thr->waiting_for_event = 1;

	/* Add this thread to the list in the event. */
      waitable_hooks_s*ep = cp->wait;
      thr->wait_next = ep->add_waiting_thread(thr);

	/* Return false to suspend this thread. */
      return false;
}

/*
 * The value of a virtual interface variable is an object that refers
 * to the scope of an interface instance.
 */
class vvp_vinterface : public vvp_object {
    public:
      explicit vvp_vinterface(__vpiScope*scope) : scope_(scope) { }
      __vpiScope*scope_;
};

/*
 * A member of an interface instance, found by name at run time.
 */
struct vif_member_s {
      enum kind_t { VEC4, REAL, STRING, EVENT };
      kind_t kind;
      vpiHandle handle;
      vvp_net_t*net;
};

/*
 * Pop a virtual interface handle from the object stack and find the
 * named member in the interface instance that the handle refers to.
 * The instruction has the operands <name>, <file>, <line>. The handle
 * may be null. That is a fatal run time error (IEEE1800-2017 25.9),
 * so this returns false after it has finished the simulation, and the
 * caller must then stop the thread.
 */
static bool vif_member(vthread_t thr, vvp_code_t cp, vif_member_s&member)
{
      static std::map<std::pair<__vpiScope*,vvp_code_t>,vif_member_s> members;

      vvp_object_t obj;
      thr->pop_object(obj);

      const vvp_vinterface*vif = obj.peek<vvp_vinterface>();
      if (vif == 0) {
	    cerr << file_names[cp->bit_idx[0]] << ":" << cp->bit_idx[1]
		 << ": FATAL: Member " << cp->text
		 << " accessed through a null virtual interface." << endl;
	    vpip_set_return_value(1);
	    schedule_finish(0);
	    return false;
      }

      std::pair<__vpiScope*,vvp_code_t> key (vif->scope_, cp);
      auto cur = members.find(key);
      if (cur != members.end()) {
	    member = cur->second;
	    return true;
      }

	// The compiler has checked that the member is a vector, real or
	// string variable or net, or a named event, of the interface.
	// The other items of the scope (arrays, scopes) are skipped.
      member.handle = nullptr;
      const std::vector<vpiHandle>&items = vif->scope_->intern;
      for (unsigned idx = 0 ; !member.handle && idx < items.size() ; idx += 1) {
	    vpiHandle item = items[idx];
	    if (const __vpiSignal*sig = dynamic_cast<__vpiSignal*>(item)) {
		  if (strcmp(sig->id.name, cp->text) != 0)
			continue;
		  member.kind = vif_member_s::VEC4;
		  member.net = sig->node;
	    } else if (const __vpiRealVar*rsig = dynamic_cast<__vpiRealVar*>(item)) {
		  if (strcmp(rsig->id.name, cp->text) != 0)
			continue;
		  member.kind = vif_member_s::REAL;
		  member.net = rsig->net;
	    } else if (const __vpiStringVar*ssig = dynamic_cast<__vpiStringVar*>(item)) {
		  if (strcmp(ssig->get_name(), cp->text) != 0)
			continue;
		  member.kind = vif_member_s::STRING;
		  member.net = ssig->get_net();
	    } else if (const __vpiNamedEvent*ev = dynamic_cast<__vpiNamedEvent*>(item)) {
		  if (strcmp(ev->get_name(), cp->text) != 0)
			continue;
		  member.kind = vif_member_s::EVENT;
		  member.net = ev->funct;
	    } else {
		  continue;
	    }
	    member.handle = item;
      }
      assert(member.handle);

      members[key] = member;
      return true;
}

/*
 * The offset of a part of a vector member is a vector on the stack. It
 * is not defined if it has x or z bits.
 */
static bool vif_pop_offset(vthread_t thr, int64_t&off)
{
      vvp_vector4_t tmp = thr->pop_vec4();
      return vector4_to_value(tmp, off, true);
}

/*
 * %scope/vif <scope-label>
 *
 * Push a handle to the interface instance.
 */
bool of_SCOPE_VIF(vthread_t thr, vvp_code_t cp)
{
      static std::map<__vpiScope*,vvp_object_t> handles;

      __vpiScope*scope = dynamic_cast<__vpiScope*> (cp->handle);
      assert(scope);

	/* There is one handle object for each interface instance, so
	   that handles to the same instance compare equal. */
      vvp_object_t&obj = handles[scope];
      if (obj.test_nil())
	    obj = vvp_object_t(new vvp_vinterface(scope));

      thr->push_object(obj);
      return true;
}

/*
 * %load/vif <name>, <file>, <line>
 *
 * Push the value of the member onto the stack of its type.
 */
bool of_LOAD_VIF(vthread_t thr, vvp_code_t cp)
{
      vif_member_s member;
      if (!vif_member(thr, cp, member))
	    return false;

      switch (member.kind) {
	  case vif_member_s::VEC4: {
		const vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (member.net->fil);
		assert(sig);
		vvp_vector4_t val;
		sig->vec4_value(val);
		thr->push_vec4(val);
		break;
	  }
	  case vif_member_s::REAL: {
		t_vpi_value val;
		val.format = vpiRealVal;
		vpi_get_value(member.handle, &val);
		thr->push_real(val.value.real);
		break;
	  }
	  case vif_member_s::STRING: {
		const vvp_fun_signal_string*fun = dynamic_cast<vvp_fun_signal_string*> (member.net->fun);
		assert(fun);
		thr->push_str(fun->get_string());
		break;
	  }
	  default:
	    assert(0);
      }

      return true;
}

/*
 * %store/vif <name>, <file>, <line>
 *
 * Write the value on the stack to the member. For a vector member, the
 * top of the vector stack is the offset of the part that is written,
 * and the value is below it.
 */
bool of_STORE_VIF(vthread_t thr, vvp_code_t cp)
{
      vif_member_s member;
      if (!vif_member(thr, cp, member))
	    return false;

      vvp_net_ptr_t ptr (member.net, 0);
      switch (member.kind) {
	  case vif_member_s::VEC4: {
		int64_t off;
		bool off_ok = vif_pop_offset(thr, off);
		vvp_vector4_t val = thr->pop_vec4();
		const vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (member.net->fil);
		assert(sig);
		unsigned sig_wid = sig->value_size();
		if (!off_ok || !resize_rval_vec(val, off, sig_wid))
		      break;
		if (off == 0 && val.size() == sig_wid)
		      vvp_send_vec4(ptr, val, thr->wt_context);
		else
		      vvp_send_vec4_pv(ptr, val, off, sig_wid, thr->wt_context);
		break;
	  }
	  case vif_member_s::REAL: {
		double val;
		pop_value(thr, val, 0);
		vvp_send(thr, ptr, val);
		break;
	  }
	  case vif_member_s::STRING: {
		string val;
		pop_value(thr, val, 0);
		vvp_send(thr, ptr, val);
		break;
	  }
	  default:
	    assert(0);
      }

      return true;
}

/*
 * %assign/vif <name>, <file>, <line>
 *
 * Schedule a nonblocking write of the value on the stack to the
 * member. The top of the vector stack is the delay. For a vector
 * member, the offset of the part that is written is below it, and the
 * value is below the offset.
 */
bool of_ASSIGN_VIF(vthread_t thr, vvp_code_t cp)
{
      vif_member_s member;
      if (!vif_member(thr, cp, member))
	    return false;

      vvp_time64_t del = 0;
      vvp_vector4_t del_val = thr->pop_vec4();
      vector4_to_value(del_val, del, false);

      switch (member.kind) {
	  case vif_member_s::VEC4: {
		int64_t off;
		bool off_ok = vif_pop_offset(thr, off);
		vvp_vector4_t val = thr->pop_vec4();
		const vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (member.net->fil);
		assert(sig);
		unsigned sig_wid = sig->value_size();
		if (!off_ok || !resize_rval_vec(val, off, sig_wid))
		      break;
		schedule_assign_vector(vvp_net_ptr_t(member.net, 0), off, sig_wid,
				       val, del);
		break;
	  }
	  case vif_member_s::REAL: {
		s_vpi_time tim;
		tim.type = vpiSimTime;
		vpip_time_to_timestruct(&tim, del);
		t_vpi_value val;
		val.format = vpiRealVal;
		val.value.real = thr->pop_real();
		vpi_put_value(member.handle, &val, &tim, vpiTransportDelay);
		break;
	  }
	  default:
	    assert(0);
      }

      return true;
}

/*
 * The events of the members that the next %wait/vif waits for. They
 * are collected by %event/vif instructions that come right before the
 * %wait/vif, so there is no other thread in between.
 */
static std::vector<vvp_net_t*> vif_pending_events;

/*
 * %event/vif <name>, <file>, <line>
 *
 * Find the event of the member. The top of the vector stack is the
 * edge (0: any change, 1: posedge, 2: negedge, 3: edge). The member is
 * only known at run time, so the edge functors are made here, on first
 * use. There is one for each member net and edge type. A named event
 * is its own event.
 */
bool of_EVENT_VIF(vthread_t thr, vvp_code_t cp)
{
      static std::map<std::pair<vvp_net_t*,unsigned>,vvp_net_t*> events;

      uint32_t edg = 0;
      vvp_vector4_t edge_val = thr->pop_vec4();
      vector4_to_value(edge_val, edg, false);
      assert(edg < 4);

      vif_member_s member;
      if (!vif_member(thr, cp, member)) {
	    vif_pending_events.clear();
	    return false;
      }

      if (member.kind == vif_member_s::EVENT) {
	    vif_pending_events.push_back(member.net);
	    return true;
      }

      vvp_net_t*&event = events[std::make_pair(member.net, (unsigned)edg)];
      if (event == 0) {
	    static const vvp_fun_edge::edge_t edges[] =
		  { vvp_edge_none, vvp_edge_posedge, vvp_edge_negedge, vvp_edge_edge };

	    event = new vvp_net_t;
	    if (edg == 0)
		  event->fun = new vvp_fun_anyedge_sa;
	    else
		  event->fun = new vvp_fun_edge_sa(edges[edg]);

	      /* Give the new functor the current value of the member,
		 so that it detects the next change. */
	    if (member.kind == vif_member_s::REAL) {
		  t_vpi_value val;
		  val.format = vpiRealVal;
		  vpi_get_value(member.handle, &val);
		  event->fun->recv_real(vvp_net_ptr_t(event, 0), val.value.real, 0);
	    } else if (member.kind == vif_member_s::STRING) {
		  const vvp_fun_signal_string*fun = dynamic_cast<vvp_fun_signal_string*> (member.net->fun);
		  assert(fun);
		  event->fun->recv_string(vvp_net_ptr_t(event, 0), fun->get_string(), 0);
	    } else {
		  const vvp_signal_value*sig = dynamic_cast<vvp_signal_value*> (member.net->fil);
		  assert(sig);
		  vvp_vector4_t val;
		  sig->vec4_value(val);
		  event->fun->recv_vec4(vvp_net_ptr_t(event, 0), val, 0);
	    }
	    member.net->link(vvp_net_ptr_t(event, 0));
      }

      vif_pending_events.push_back(event);
      return true;
}

/*
 * %wait/vif
 *
 * Wait for any of the events that the %event/vif instructions before
 * this one found. A list of several events is waited for through an
 * "or" of the events, which is made on first use, like the edges.
 */
bool of_WAIT_VIF(vthread_t thr, vvp_code_t)
{
      static std::map<std::vector<vvp_net_t*>,vvp_net_t*> lists;

      assert(! vif_pending_events.empty());
      vvp_net_t*event = vif_pending_events[0];
      if (vif_pending_events.size() > 1) {
	    vvp_net_t*&base_net = lists[vif_pending_events];
	    if (base_net == 0) {
		  base_net = new vvp_net_t;
		  base_net->fun = new vvp_fun_event_or_sa(base_net);
		    /* The data values and the ports do not matter, so
		       all the nets share the functor. */
		  vvp_net_t*curr_net = base_net;
		  for (unsigned idx = 0 ; idx < vif_pending_events.size() ; idx += 1) {
			if (idx > 0 && (idx % 4) == 0) {
			      curr_net = new vvp_net_t;
			      curr_net->fun = base_net->fun;
			}
			vif_pending_events[idx]->link(vvp_net_ptr_t(curr_net, idx % 4));
		  }
	    }
	    event = base_net;
      }
      vif_pending_events.clear();

      assert(! thr->i_am_in_function);
      assert(! thr->waiting_for_event);
      thr->waiting_for_event = 1;

      waitable_hooks_s*ep = dynamic_cast<waitable_hooks_s*> (event->fun);
      assert(ep);
      thr->wait_next = ep->add_waiting_thread(thr);

      return false;
}

/*
 * %wait/obj <pid>
 *
 * Pop a class object from the object stack and wait for the event that
 * is its property <pid>. The event object is pushed in place of the
 * class object, so the thread holds the event for as long as it is in
 * the list of waiting threads. The code that follows pops it.
 *
 * A null object has no event to wait for. Report that, and leave the
 * thread asleep, since there is nothing that can wake it up.
 */
bool of_WAIT_OBJ(vthread_t thr, vvp_code_t cp)
{
      assert(! thr->i_am_in_function);
      assert(! thr->waiting_for_event);

      vvp_object_t obj;
      thr->pop_object(obj);

      vvp_cobject*cobj = obj.peek<vvp_cobject>();
      if (cobj == 0) {
	    cerr << thr->get_fileline()
	         << "Error: wait for an event through a null object handle."
	         << endl;
	    thr->push_object(vvp_object_t());
	    return false;
      }

      vvp_object_t val;
      cobj->get_object(cp->number, val, 0);
      thr->push_object(val);

      vvp_event_object*event = val.peek<vvp_event_object>();
      thr->waiting_for_event = 1;
      thr->wait_next = event->add_waiting_thread(thr);

	/* Return false to suspend this thread. */
      return false;
}

/*
 * Implement the %wait/fork (SystemVerilog) instruction by suspending
 * the current thread until all the detached children have finished.
 */
bool of_WAIT_FORK(vthread_t thr, vvp_code_t)
{
	/* If a %wait/fork is being executed then the parent thread
	 * cannot be waiting in a join or already waiting. */
      assert(! thr->i_am_in_function);
      assert(! thr->i_am_joining);
      assert(! thr->i_am_waiting);

	/* There should be no active children when waiting. */
      assert(thr->children.empty());

	/* If there are no detached children then there is nothing to
	 * wait for. */
      if (thr->detached_children.empty()) return true;

	/* Flag that this process is waiting for the detached children
	 * to finish and suspend it. */
      thr->i_am_waiting = 1;
      thr->flush_if_reports_on_resume = true;
      return false;
}

/*
 * %xnor
 */
bool of_XNOR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valr = thr->pop_vec4();
      vvp_vector4_t&vall = thr->peek_vec4();
      assert(vall.size() == valr.size());

      vall ^= valr;
      vall.invert();

      return true;
}

/*
 * %xor
 */
bool of_XOR(vthread_t thr, vvp_code_t)
{
      vvp_vector4_t valr = thr->pop_vec4();
      vvp_vector4_t&vall = thr->peek_vec4();
      assert(vall.size() == valr.size());

      vall ^= valr;

      return true;
}


bool of_ZOMBIE(vthread_t thr, vvp_code_t)
{
      thr->pc = codespace_null();
      if ((thr->parent == 0) && (thr->children.empty())) {
	    if (thr->delay_delete)
		  schedule_del_thr(thr);
	    else
		  vthread_delete(thr);
      }
      return false;
}

/*
 * This is a phantom opcode used to call user defined functions. It
 * is used in code generated by the .ufunc statement. It contains a
 * pointer to the executable code of the function and a pointer to
 * a ufunc_core object that has all the port information about the
 * function.
 */
static bool do_exec_ufunc(vthread_t thr, vvp_code_t cp, vthread_t child)
{
      __vpiScope*child_scope = cp->ufunc_core_ptr->func_scope();
      assert(child_scope);

      assert(child_scope->get_type_code() == vpiFunction);
      assert(thr->children.empty());


        /* We can take a number of shortcuts because we know that a
           continuous assignment can only occur in a static scope. */
      assert(thr->wt_context == 0);
      assert(thr->rd_context == 0);

        /* If an automatic function, allocate a context for this call. */
      vvp_context_t child_context = 0;
      if (child_scope->is_automatic()) {
            child_context = vthread_alloc_context(child_scope);
            thr->wt_context = child_context;
            thr->rd_context = child_context;
      }

      child->wt_context = child_context;
      child->rd_context = child_context;

	/* Copy all the inputs to the ufunc object to the port
	   variables of the function. This copies all the values
	   atomically. */
      cp->ufunc_core_ptr->assign_bits_to_ports(child_context);
      child->delay_delete = 1;

      child->parent = thr;
      thr->children.insert(child);
	// This should be the only child
      assert(thr->children.size()==1);

      child->is_scheduled = 1;
      child->i_am_in_function = 1;
      vthread_run(child);
      running_thread = thr;

      if (child->i_have_ended) {
	    do_join(thr, child);
            return true;
      } else {
	    thr->i_am_joining = 1;
	    return false;
      }
}

bool of_EXEC_UFUNC_REAL(vthread_t thr, vvp_code_t cp)
{
      __vpiScope*child_scope = cp->ufunc_core_ptr->func_scope();
      assert(child_scope);

      vpiScopeFunction*scope_func = dynamic_cast<vpiScopeFunction*>(child_scope);
      assert(scope_func);

      vthread_t child = vthread_new(cp->cptr, child_scope);

      do_init_func_real_ret_val(thr, child, scope_func);

      bool ret = do_exec_ufunc(thr, cp, child);

      do_save_func_real_ret_val(thr, scope_func);

      return ret;
}

bool of_EXEC_UFUNC_VEC4(vthread_t thr, vvp_code_t cp)
{
      __vpiScope*child_scope = cp->ufunc_core_ptr->func_scope();
      assert(child_scope);

      vpiScopeFunction*scope_func = dynamic_cast<vpiScopeFunction*>(child_scope);
      assert(scope_func);

      vthread_t child = vthread_new(cp->cptr, child_scope);

      do_init_func_vec4_ret_val(thr, child, scope_func);

      bool ret = do_exec_ufunc(thr, cp, child);

      do_save_func_vec4_ret_val(thr, scope_func);

      return ret;
}

/*
 * This is a phantom opcode used to harvest the result of calling a user
 * defined function. It is used in code generated by the .ufunc statement.
 */
bool of_REAP_UFUNC(vthread_t thr, vvp_code_t cp)
{
      __vpiScope*child_scope = cp->ufunc_core_ptr->func_scope();
      assert(child_scope);

	/* Copy the output from the result variable to the output
	   ports of the .ufunc device. */
      cp->ufunc_core_ptr->finish_thread();

        /* If an automatic function, free the context for this call. */
      if (child_scope->is_automatic()) {
            vthread_free_context(thr->rd_context, child_scope);
            thr->wt_context = 0;
            thr->rd_context = 0;
      }

      return true;
}

/*
 * Associative arrays (IEEE1800-2017 7.8). The %assoc/ix instructions
 * turn the key on the stack into a slot of the array, so that the
 * %load/dar and %store/dar instructions can then access the entry.
 */
static vvp_assoc* assoc_of(vvp_net_t*net)
{
      vvp_fun_signal_object*obj = dynamic_cast<vvp_fun_signal_object*> (net->fun);
      assert(obj);
      return obj->get_object().peek<vvp_assoc>();
}

static vvp_assoc* assoc_for_write(vthread_t thr, vvp_net_t*net, const char*code)
{
      vvp_assoc*aa = assoc_of(net);
      if (aa == nullptr) {
	    vvp_assoc*tmp = vvp_assoc::create(code);
	    assert(tmp);
	    vvp_object_t val (tmp);
	    vvp_net_ptr_t ptr (net, 0);
	    vvp_send_object(ptr, val, thr->wt_context);
	    aa = assoc_of(net);
	    assert(aa);
      }
      return aa;
}

static void assoc_set_slot(vthread_t thr, unsigned reg, const vvp_assoc*aa,
			   const std::string*key, bool warn)
{
      unsigned slot;
      if (aa && key && aa->find(*key, slot)) {
	    thr->words[reg].w_int = slot;
	    thr->flags[4] = BIT4_0;
	    return;
      }

      thr->words[reg].w_int = 0;
      thr->flags[4] = BIT4_1;
      if (warn)
	    cerr << thr->get_fileline()
	         << "Warning: reading " << (key ? "a nonexistent" : "an undefined")
	         << " associative array entry, returning the default value."
	         << endl;
}

/*
 * %assoc/ix/str <var>, <reg>, <warn>
 * %assoc/ix/v <var>, <reg>, <warn>
 *   Pop the key (string or vec4 stack) and look it up. If it is there,
 *   put its slot in index register <reg> and clear flag 4. If not (or the
 *   key has x or z bits), set flag 4, and when <warn> is 1 (a read)
 *   print the warning IEEE1800-2017 7.8.6 asks for.
 */
bool of_ASSOC_IX_STR(vthread_t thr, vvp_code_t cp)
{
      std::string key = thr->pop_str();
      assoc_set_slot(thr, cp->bit_idx[0], assoc_of(cp->net), &key,
		     cp->bit_idx[1]);
      return true;
}

bool of_ASSOC_IX_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t val = thr->pop_vec4();
      const vvp_assoc*aa = assoc_of(cp->net);
      std::string key;
      bool ok = !val.has_xz();
      if (ok && aa) ok = aa->encode_key(val, key);
      assoc_set_slot(thr, cp->bit_idx[0], aa, ok ? &key : nullptr,
		     cp->bit_idx[1]);
      return true;
}

/*
 * %assoc/ix/str/w "<code>", <var>
 * %assoc/ix/v/w "<code>", <var>
 *   Pop the key and find or add its entry, making the array (of the type
 *   <code>) if the variable is still null. The slot goes to index
 *   register 3 and flag 4 is cleared. An integral key with x or z bits
 *   sets flag 4 instead, so the following store warns and does nothing.
 */
bool of_ASSOC_IX_STR_W(vthread_t thr, vvp_code_t cp)
{
      std::string key = thr->pop_str();
      vvp_assoc*aa = assoc_for_write(thr, cp->net2, cp->text);
      thr->words[3].w_int = aa->insert(key);
      thr->flags[4] = BIT4_0;
      return true;
}

bool of_ASSOC_IX_V_W(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t val = thr->pop_vec4();
      vvp_assoc*aa = assoc_for_write(thr, cp->net2, cp->text);
      std::string key;
      if (aa->encode_key(val, key)) {
	    thr->words[3].w_int = aa->insert(key);
	    thr->flags[4] = BIT4_0;
      } else {
	    thr->words[3].w_int = 0;
	    thr->flags[4] = BIT4_1;
      }
      return true;
}

/*
 * %assoc/delete <var>
 *   Remove the entry whose slot is in index register 3, unless flag 4
 *   says that the key was not found.
 */
bool of_ASSOC_DELETE(vthread_t thr, vvp_code_t cp)
{
      vvp_assoc*aa = assoc_of(cp->net);
      if (aa && thr->flags[4] == BIT4_0)
	    aa->erase_slot(thr->words[3].w_int);
      return true;
}

/*
 * %assoc/iter/str <var>, <op>
 * %assoc/iter/v <var>, <op>
 *   Pop a key and push the first (op 0), last (1), next (2) or previous
 *   (3) key of the array. Flag 4 is set if there is one; if not, the
 *   popped key is pushed back unchanged and flag 4 is cleared.
 */
bool of_ASSOC_ITER_STR(vthread_t thr, vvp_code_t cp)
{
      std::string key = thr->pop_str();
      const vvp_assoc*aa = assoc_of(cp->net);
      std::string to;
      if (aa && aa->step(cp->bit_idx[0], key, to)) {
	    thr->push_str(to);
	    thr->flags[4] = BIT4_1;
      } else {
	    thr->push_str(key);
	    thr->flags[4] = BIT4_0;
      }
      return true;
}

bool of_ASSOC_ITER_V(vthread_t thr, vvp_code_t cp)
{
      vvp_vector4_t val = thr->pop_vec4();
      const vvp_assoc*aa = assoc_of(cp->net);
      int op = cp->bit_idx[0];
      std::string from, to;
      bool ok = false;
      if (aa && (op < 2 || aa->encode_key(val, from)))
	    ok = aa->step(op, from, to);
      if (ok) {
	    vvp_vector4_t res (val.size());
	    aa->decode_key(to, res);
	    thr->push_vec4(res);
	    thr->flags[4] = BIT4_1;
      } else {
	    thr->push_vec4(val);
	    thr->flags[4] = BIT4_0;
      }
      return true;
}

/*
 * %assoc/query <var>, <op>
 *   Push a 32-bit integer for an associative array with integral keys:
 *   op 0/1 gives the lowest/highest key or x if empty, op 2 the size.
 */
bool of_ASSOC_QUERY(vthread_t thr, vvp_code_t cp)
{
      const vvp_assoc*aa = assoc_of(cp->net);
      int op = cp->bit_idx[0];
      vvp_vector4_t res (32, BIT4_X);
      if (op == 2) {
	    res = vvp_vector4_t(32, BIT4_0);
	    if (aa) {
		  unsigned long tmp[1];
		  tmp[0] = (unsigned long)aa->get_size() & 0xffffffffUL;
		  res.setarray(0, 32, tmp);
	    }
      } else if (aa) {
	    std::string key;
	    if (aa->step(op, std::string(), key))
		  aa->decode_key(key, res);
      }
      thr->push_vec4(res);
      return true;
}
