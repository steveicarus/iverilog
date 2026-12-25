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
# include  <map>
# include  <string>
# include  <vector>

class vvp_darray : public vvp_object {

    public:
      inline vvp_darray() { }
      virtual ~vvp_darray() override;

	/* Make a dynamic array from the type code of its words, as used
	 * by %new/darray or by the properties of a .class. Nil for a bad
	 * code. */
      static vvp_darray* create(const char*type, size_t size);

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

/*
 * An associative array (IEEE1800-2017 7.8). The values live in slots,
 * and a sorted map takes a key to its slot. The darray word access
 * methods take a slot, so the %load/dar and %store/dar instructions work
 * on an associative array once %assoc/ix has looked up the key.
 *
 * A key is kept as a string that sorts in the order of the standard: a
 * string key as is; an integral key as its bits, most significant first,
 * with the sign bit inverted when the index type is signed. A wildcard
 * key drops its leading zeros and sorts by length first.
 */
class vvp_assoc : public vvp_darray {

    public:
      enum key_kind_t { KEY_STRING, KEY_UNSIGNED, KEY_SIGNED, KEY_WILDCARD };
      enum elem_kind_t { ELEM_VEC4, ELEM_VEC2, ELEM_REAL, ELEM_STRING,
			 ELEM_OBJECT };

      vvp_assoc(key_kind_t key_kind, elem_kind_t elem_kind, unsigned wid);
      ~vvp_assoc() override;

	// Make an empty array from a type code "<key>:<element>" (see
	// the %assoc/ix/str/w instruction). Nil for a bad code.
      static vvp_assoc* create(const char*code);

      inline key_kind_t key_kind() const { return key_kind_; }

	// The number of entries.
      size_t get_size(void) const override;

	// Encode an integral key. False if it has x or z bits.
      bool encode_key(const vvp_vector4_t&val, std::string&key) const;
	// Decode an integral key into val, keeping the width of val.
      void decode_key(const std::string&key, vvp_vector4_t&val) const;

      bool find(const std::string&key, unsigned&slot) const;
      unsigned insert(const std::string&key);
      void erase_slot(unsigned slot);
	// Step from a key: 0 first, 1 last, 2 next, 3 prev. False if
	// there is no such key.
      bool step(int op, const std::string&from, std::string&to) const;

      void set_word(unsigned adr, const vvp_vector4_t&value) override;
      void get_word(unsigned adr, vvp_vector4_t&value) override;
      void set_word(unsigned adr, double value) override;
      void get_word(unsigned adr, double&value) override;
      void set_word(unsigned adr, const std::string&value) override;
      void get_word(unsigned adr, std::string&value) override;
      void set_word(unsigned adr, const vvp_object_t&value) override;
      void get_word(unsigned adr, vvp_object_t&value) override;

      void shallow_copy(const vvp_object*obj) override;
      vvp_object* duplicate(void) const override;

    private:
      struct key_less {
	    bool by_length;
	    bool operator() (const std::string&a, const std::string&b) const;
      };
      typedef std::map<std::string, unsigned, key_less> key_map_t;

      bool slot_used_(unsigned slot) const;
      void add_slot_();
      void init_slot_(unsigned slot);
      void free_slot_(unsigned slot);

      key_kind_t key_kind_;
      elem_kind_t elem_kind_;
      unsigned wid_;
	// The keys, each with its slot.
      key_map_t keys_;
	// The key of each slot, or keys_.end() if the slot is free.
      std::vector<key_map_t::const_iterator> slot_keys_;
      std::vector<unsigned> free_;
	// The values by slot. Only the vector that matches elem_kind_ is
	// used (vec_ for both 4-state and 2-state elements), so an entry
	// holds only its own element type.
      std::vector<vvp_vector4_t> vec_;
      std::vector<double> real_;
      std::vector<std::string> str_;
      std::vector<vvp_object_t> obj_;
};

extern std::string get_fileline();

#endif /* IVL_vvp_darray_H */
