#ifndef IVL_vvp_darray_H
#define IVL_vvp_darray_H
/*
 * Copyright (c) 2012-2025 Stephen Williams (steve@icarus.com)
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

# include  "vvp_object.h"
# include  "vvp_net.h"
# include  <deque>
# include  <string>
# include  <vector>

class vvp_darray : public vvp_object {

    public:
      inline vvp_darray() { }
      virtual ~vvp_darray() override;

      virtual size_t get_size(void) const =0;

      virtual void set_word(unsigned adr, const vvp_vector4_t&value);
      virtual void get_word(unsigned adr, vvp_vector4_t&value);

      virtual void set_word(unsigned adr, double value);
      virtual void get_word(unsigned adr, double&value);

      virtual void set_word(unsigned adr, const std::string&value);
      virtual void get_word(unsigned adr, std::string&value);

      virtual void set_word(unsigned adr, const vvp_object_t&value);
      virtual void get_word(unsigned adr, vvp_object_t&value);

      virtual vvp_vector4_t get_bitstream(bool as_vec4);

	/* In-place element order reversal (dynamic arrays and queues). */
      virtual void reverse_elems(void);

	/* sort: ascending if true, descending if false; shuffle randomizes. */
      virtual void sort_elems(bool ascending);
      /* Signed element ordering; falls back to sort_elems(). */
      virtual void sort_elems_signed(bool ascending);
      virtual void shuffle_elems(void);
};

template <class TYPE> class vvp_darray_atom : public vvp_darray {

    public:
      explicit inline vvp_darray_atom(size_t siz) : array_(siz) { }
      ~vvp_darray_atom() override;

      size_t get_size(void) const override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void shuffle_elems(void) override;
      void set_word(unsigned adr, const vvp_vector4_t&value) override;
      void get_word(unsigned adr, vvp_vector4_t&value) override;
      void shallow_copy(const vvp_object*obj) override;
      vvp_object* duplicate(void) const override;
      vvp_vector4_t get_bitstream(bool as_vec4) override;

    private:
      std::vector<TYPE> array_;
};

class vvp_darray_vec4 : public vvp_darray {

    public:
      inline vvp_darray_vec4(size_t siz, unsigned word_wid) :
                             array_(siz), word_wid_(word_wid) { }
      ~vvp_darray_vec4() override;

      size_t get_size(void) const override;
      void set_word(unsigned adr, const vvp_vector4_t&value) override;
      void get_word(unsigned adr, vvp_vector4_t&value) override;
      void shallow_copy(const vvp_object*obj) override;
      vvp_object* duplicate(void) const override;
      vvp_vector4_t get_bitstream(bool as_vec4) override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void sort_elems_signed(bool ascending) override;
      void shuffle_elems(void) override;

    private:
      std::vector<vvp_vector4_t> array_;
      unsigned word_wid_;
};

class vvp_darray_vec2 : public vvp_darray {

    public:
      inline vvp_darray_vec2(size_t siz, unsigned word_wid) :
                             array_(siz), word_wid_(word_wid) { }
      ~vvp_darray_vec2() override;

      size_t get_size(void) const override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void shuffle_elems(void) override;
      void set_word(unsigned adr, const vvp_vector4_t&value) override;
      void get_word(unsigned adr, vvp_vector4_t&value) override;
      void shallow_copy(const vvp_object*obj) override;
      vvp_object* duplicate(void) const override;
      vvp_vector4_t get_bitstream(bool as_vec4) override;

    private:
      std::vector<vvp_vector2_t> array_;
      unsigned word_wid_;
};

class vvp_darray_real : public vvp_darray {

    public:
      explicit inline vvp_darray_real(size_t siz) : array_(siz) { }
      ~vvp_darray_real() override;

      size_t get_size(void) const override;
      void set_word(unsigned adr, double value) override;
      void get_word(unsigned adr, double&value) override;
      void shallow_copy(const vvp_object*obj) override;
      vvp_object* duplicate(void) const override;
      vvp_vector4_t get_bitstream(bool as_vec4) override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void shuffle_elems(void) override;

    private:
      std::vector<double> array_;
};

class vvp_darray_string : public vvp_darray {

    public:
      explicit inline vvp_darray_string(size_t siz) : array_(siz) { }
      ~vvp_darray_string() override;

      size_t get_size(void) const override;
      void set_word(unsigned adr, const std::string&value) override;
      void get_word(unsigned adr, std::string&value) override;
      void shallow_copy(const vvp_object*obj) override;
      vvp_object* duplicate(void) const override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void shuffle_elems(void) override;

    private:
      std::vector<std::string> array_;
};

class vvp_darray_object : public vvp_darray {

    public:
      explicit inline vvp_darray_object(size_t siz) : array_(siz) { }
      ~vvp_darray_object() override;

      size_t get_size(void) const override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void shuffle_elems(void) override;
      void set_word(unsigned adr, const vvp_object_t&value) override;
      void get_word(unsigned adr, vvp_object_t&value) override;
      void shallow_copy(const vvp_object*obj) override;
      vvp_object* duplicate(void) const override { return new vvp_darray_object(*this); }

    private:
      std::vector<vvp_object_t> array_;
};

class vvp_queue : public vvp_darray {

    public:
      inline vvp_queue(void) { }
      ~vvp_queue() override;

      virtual size_t get_size(void) const override =0;
      virtual void copy_elems(vvp_object_t src, unsigned max_size);

      virtual void set_word_max(unsigned adr, const vvp_vector4_t&value, unsigned max_size);
      virtual void insert(unsigned idx, const vvp_vector4_t&value, unsigned max_size);
      virtual void push_back(const vvp_vector4_t&value, unsigned max_size);
      virtual void push_front(const vvp_vector4_t&value, unsigned max_size);

      virtual void set_word_max(unsigned adr, double value, unsigned max_size);
      virtual void insert(unsigned idx, double value, unsigned max_size);
      virtual void push_back(double value, unsigned max_size);
      virtual void push_front(double value, unsigned max_size);

      virtual void set_word_max(unsigned adr, const std::string&value, unsigned max_size);
      virtual void insert(unsigned idx, const std::string&value, unsigned max_size);
      virtual void push_back(const std::string&value, unsigned max_size);
      virtual void push_front(const std::string&value, unsigned max_size);

      virtual void set_word_max(unsigned adr, const vvp_object_t&value, unsigned max_size);
      virtual void insert(unsigned idx, const vvp_object_t&value, unsigned max_size);
      virtual void push_back(const vvp_object_t&value, unsigned max_size);
      virtual void push_front(const vvp_object_t&value, unsigned max_size);

      virtual void pop_back(void) =0;
      virtual void pop_front(void)=0;
      virtual void erase(unsigned idx)=0;
      virtual void erase_tail(unsigned idx)=0;
};

class vvp_queue_real : public vvp_queue {

    public:
      size_t get_size(void) const override { return queue.size(); };
      void copy_elems(vvp_object_t src, unsigned max_size) override;
      void set_word_max(unsigned adr, double value, unsigned max_size) override;
      void set_word(unsigned adr, double value) override;
      void get_word(unsigned adr, double&value) override;
      void insert(unsigned idx, double value, unsigned max_size) override;
      void push_back(double value, unsigned max_size) override;
      void push_front(double value, unsigned max_size) override;
      void pop_back(void) override { queue.pop_back(); };
      void pop_front(void) override { queue.pop_front(); };
      void erase(unsigned idx) override;
      void erase_tail(unsigned idx) override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void sort_values(vvp_darray&values, bool descending) const;
      void shuffle_elems(void) override;
      vvp_object* duplicate(void) const override { return new vvp_queue_real(*this); }

    private:
      std::deque<double> queue;
};

class vvp_queue_string : public vvp_queue {

    public:
      size_t get_size(void) const override { return queue.size(); };
      void copy_elems(vvp_object_t src, unsigned max_size) override;
      void set_word_max(unsigned adr, const std::string&value, unsigned max_size) override;
      void set_word(unsigned adr, const std::string&value) override;
      void get_word(unsigned adr, std::string&value) override;
      void insert(unsigned idx, const std::string&value, unsigned max_size) override;
      void push_back(const std::string&value, unsigned max_size) override;
      void push_front(const std::string&value, unsigned max_size) override;
      void pop_back(void) override { queue.pop_back(); };
      void pop_front(void) override { queue.pop_front(); };
      void erase(unsigned idx) override;
      void erase_tail(unsigned idx) override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void sort_values(vvp_darray&values, bool descending) const;
      void shuffle_elems(void) override;
      vvp_object* duplicate(void) const override { return new vvp_queue_string(*this); }

    private:
      std::deque<std::string> queue;
};

/*
 * A queue of class handles.
 */
class vvp_queue_object : public vvp_queue {

    public:
      size_t get_size(void) const override { return queue.size(); };
      void copy_elems(vvp_object_t src, unsigned max_size) override;
      void set_word_max(unsigned adr, const vvp_object_t&value, unsigned max_size) override;
      void set_word(unsigned adr, const vvp_object_t&value) override;
      void get_word(unsigned adr, vvp_object_t&value) override;
      void insert(unsigned idx, const vvp_object_t&value, unsigned max_size) override;
      void push_back(const vvp_object_t&value, unsigned max_size) override;
      void push_front(const vvp_object_t&value, unsigned max_size) override;
      void pop_back(void) override { queue.pop_back(); };
      void pop_front(void) override { queue.pop_front(); };
      void erase(unsigned idx) override;
      void erase_tail(unsigned idx) override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void shuffle_elems(void) override;
      vvp_object* duplicate(void) const override { return new vvp_queue_object(*this); }

    private:
      std::deque<vvp_object_t> queue;
};

class vvp_queue_vec4 : public vvp_queue {

    public:
	/* The element width is needed to return a properly sized value
	 * for an out of range read, including a read of an empty queue
	 * that has no element to take the width from. */
      explicit inline vvp_queue_vec4(unsigned word_wid) : word_wid_(word_wid) { }

      size_t get_size(void) const override { return queue.size(); };
      void copy_elems(vvp_object_t src, unsigned max_size) override;
      void set_word_max(unsigned adr, const vvp_vector4_t&value, unsigned max_size) override;
      void set_word(unsigned adr, const vvp_vector4_t&value) override;
      void get_word(unsigned adr, vvp_vector4_t&value) override;
      void insert(unsigned idx, const vvp_vector4_t&value, unsigned max_size) override;
      void push_back(const vvp_vector4_t&value, unsigned max_size) override;
      void push_front(const vvp_vector4_t&value, unsigned max_size) override;
      void pop_back(void) override { queue.pop_back(); };
      void pop_front(void) override { queue.pop_front(); };
      void erase(unsigned idx) override;
      void erase_tail(unsigned idx) override;
      void reverse_elems(void) override;
      void sort_elems(bool ascending) override;
      void sort_elems_signed(bool ascending) override;
      void sort_values(vvp_darray&values, bool descending, bool is_signed) const;
      void shuffle_elems(void) override;
      vvp_object* duplicate(void) const override { return new vvp_queue_vec4(*this); }

    private:
      std::deque<vvp_vector4_t> queue;
      unsigned word_wid_;
};

extern std::string get_fileline();

#endif /* IVL_vvp_darray_H */
