/*=============================================================================
   Copyright (c) 2016-2026 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]

   Stress tests for text entry. Seeded random sessions drive a text box and
   an input box through the view, as a user would: typing, the arrow keys,
   Home and End, deletion, the clipboard, Enter, the mouse, undo and redo.

   After every step the selection must be in range and the UTF-8 and UTF-32
   texts must agree. In the model sessions, every edit is checked against a
   model computed from the selection the edit was made at. In the history
   sessions, undoing every step must give back the starting text, and
   redoing as many steps the final one.

   The number of steps per session is TEXT_STRESS_STEPS, 1500 by default.
=============================================================================*/
#include "test_support.hpp"
#include <infra/utf8_utils.hpp>
#include <algorithm>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace cycfi::elements;
using namespace cycfi::elements::test;
using cycfi::to_utf8;
using cycfi::to_utf32;

namespace
{
   int steps()
   {
      if (auto const* s = std::getenv("TEXT_STRESS_STEPS"))
         return std::max(1, std::atoi(s));
      return 1500;
   }

   struct restore_theme
   {
      ~restore_theme() { set_theme(theme{}); }
   };

   // What a user types: ASCII, accents and a combining mark, CJK, Hebrew
   // and an emoji outside the basic plane.
   char32_t const typed[] = {
      U'a', U'b', U'Z', U' ', U' ', U'.', U',', U'0', U'é', U'́',
      U'中', U'ש', U'\U0001F600', U'-', U'w'
   };

   // What a clipboard holds: plain text, line breaks, an emoji, a long run,
   // the empty string, and, in the headless host's own clipboard, invalid
   // or truncated UTF-8. A system clipboard holds text only.
   std::vector<std::string> const clips = {
      "x", "hello world", "two\nlines", "crlf\r\nend", "\xF0\x9F\x98\x80",
      std::string(300, 'q') + " tail", "", "\n", "  ",
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      "\xff\xfe broken", "cut \xF0\x9F"
#endif
   };

   int const word_mods[] = {mod_alt, mod_control};

   mouse_button mouse(point p, bool down, int clicks, int mods)
   {
      mouse_button btn{};
      btn.down = down;
      btn.state = mouse_button::left;
      btn.num_clicks = clicks;
      btn.pos = p;
      btn.modifiers = mods;
      return btn;
   }

   template <typename Box>
   void put_in_view(test_view& tv, std::shared_ptr<Box> e);

   // An editable text box in a scroller narrower and shorter than its text.
   template <>
   void put_in_view<basic_text_box>(
      test_view& tv, std::shared_ptr<basic_text_box> e)
   {
      tv.view_.content(
         margin({10, 10, 10, 10}, scroller(hold(e), no_hscroll)),
         box(rgba(0, 0, 0, 255))
      );
   }

   // An input box, framed, in a tile with a text box below it, so the
   // focus has somewhere to go.
   template <>
   void put_in_view<basic_input_box>(
      test_view& tv, std::shared_ptr<basic_input_box> e)
   {
      tv.view_.content(
         margin({10, 10, 10, 10},
            vtile(
               input_box(hold(e)),
               basic_text_box("below")
            )),
         box(rgba(0, 0, 0, 255))
      );
   }

   // Click the box to give it the focus.
   template <typename Box>
   void focus(test_view& tv, std::shared_ptr<Box> const& box)
   {
      for (int i = 0; i != 2 && !box->is_focus(); ++i)
      {
         tv.view_.click(mouse({20, 20}, true, 1, 0));
         tv.view_.click(mouse({20, 20}, false, 1, 0));
      }
   }

   template <typename Box>
   std::shared_ptr<Box> make_box(std::string const& initial)
   {
      if constexpr (std::is_same_v<Box, basic_input_box>)
      {
         auto box = share(basic_input_box("Type here"));
         box->set_text(initial);
         return box;
      }
      else
      {
         return share(basic_text_box(initial));
      }
   }

   // A seeded random session on a box in a view of its own.
   template <typename Box>
   struct session
   {
      session(unsigned seed, std::string const& initial);

      int pick(int n);
      bool chance(int percent);
      char32_t pick_char();
      point pick_point();

      void key(key_code k, int mods = 0);
      void fill_clipboard();
      void focus_box();
      void redraw();
      void sometimes_redraw();
      void check_invariants();

      // Steps that may move the caret or the selection but never change
      // the text: arrows, Home and End, select all, copy, the mouse.
      void navigate();
      void move_by_key(int word_mod, int word_shift_mod);
      void click_or_drag();
      void select_from_code();

      static constexpr bool   input = std::is_same_v<Box, basic_input_box>;
      static constexpr point  size = {240, 140};

      unsigned                seed;
      std::shared_ptr<Box>    box;
      test_view               tv;
      std::mt19937            rng;
      int                     step = 0;
      std::string             last;
   };

   template <typename Box>
   session<Box>::session(unsigned seed_, std::string const& initial)
    : seed{seed_}
    , box{make_box<Box>(initial)}
    , tv{extent{size.x, size.y}, 1}
    , rng{seed_}
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      headless::open(tv.view_);
#endif
      put_in_view(tv, box);
      redraw();
   }

   template <typename Box>
   int session<Box>::pick(int n)
   {
      return std::uniform_int_distribution<int>{0, n - 1}(rng);
   }

   template <typename Box>
   bool session<Box>::chance(int percent)
   {
      return pick(100) < percent;
   }

   template <typename Box>
   char32_t session<Box>::pick_char()
   {
      return typed[pick(int(std::size(typed)))];
   }

   template <typename Box>
   point session<Box>::pick_point()
   {
      // Braces: x is picked first.
      return point{float(pick(int(size.x))), float(pick(int(size.y)))};
   }

   template <typename Box>
   void session<Box>::key(key_code k, int mods)
   {
      tv.view_.key(key_info{k, key_action::press, mods});
   }

   template <typename Box>
   void session<Box>::fill_clipboard()
   {
      if (chance(40))
         clipboard_text(clips[pick(int(clips.size()))]);
   }

   template <typename Box>
   void session<Box>::focus_box()
   {
      if (!box->is_focus() || chance(2))
         focus(tv, box);
   }

   template <typename Box>
   void session<Box>::redraw()
   {
      tv.view_.layout();
      tv.draw();
   }

   template <typename Box>
   void session<Box>::sometimes_redraw()
   {
      if (chance(15))
         tv.view_.poll();
      if (chance(20))
         redraw();
   }

   // The selection is in range, and both ends are set or neither is.
   template <typename Box>
   void session<Box>::check_invariants()
   {
      auto length = int(box->get_text().size());
      auto s = box->select_start();
      auto e = box->select_end();
      INFO("step " << step << " after " << last << ": size " << length
         << " select " << s << ", " << e);
      REQUIRE(s >= -1);
      REQUIRE(e >= -1);
      REQUIRE(s <= length);
      REQUIRE(e <= length);
      REQUIRE((s == -1) == (e == -1));
      REQUIRE(to_utf32(box->get_utf8()) == std::u32string{box->get_text()});
   }

   template <typename Box>
   void session<Box>::navigate()
   {
      // Both are picked at every step, used or not, one after the other.
      int const word_mod = word_mods[pick(2)];
      int const word_shift_mod = mod_shift | word_mods[pick(2)];

      switch (pick(5))
      {
         case 0: case 1:
            move_by_key(word_mod, word_shift_mod);
            break;
         case 2:
            last = "select all or copy";
            key(chance(50)? key_code::a : key_code::c, mod_action);
            break;
         case 3:
            click_or_drag();
            break;
         default:
            select_from_code();
            break;
      }
   }

   template <typename Box>
   void session<Box>::move_by_key(int word_mod, int word_shift_mod)
   {
      static key_code const keys[] = {
         key_code::left, key_code::right, key_code::up, key_code::down,
         key_code::home, key_code::end
      };
      int const mods[] = {
         0, mod_shift, word_mod, word_shift_mod,
         mod_action, mod_action | mod_shift
      };
      auto k = pick(6);
      auto m = mods[pick(6)];
      last = "key " + std::to_string(k) + " mods " + std::to_string(m);
      key(keys[k], m);
   }

   // A click, a double or a triple click, maybe extended with Shift, maybe
   // dragged.
   template <typename Box>
   void session<Box>::click_or_drag()
   {
      point p = pick_point();
      int clicks = 1 + pick(3);
      int m = chance(20)? mod_shift : 0;
      last = "click " + std::to_string(clicks)
         + " mods " + std::to_string(m);
      tv.view_.click(mouse(p, true, clicks, m));
      if (chance(40))
      {
         p = pick_point();
         tv.view_.drag(mouse(p, true, clicks, m));
      }
      tv.view_.click(mouse(p, false, clicks, m));
   }

   // Setting the selection from code, sometimes out of range.
   template <typename Box>
   void session<Box>::select_from_code()
   {
      last = "select from code";
      box->select_start(pick(int(box->get_text().size()) + 4) - 2);
      box->select_end(pick(int(box->get_text().size()) + 4) - 2);
      if ((box->select_start() == -1) != (box->select_end() == -1))
         box->select_none();
   }

   // A model session: random edits, each checked against the model.
   template <typename Box>
   struct model_session : session<Box>
   {
      using base = session<Box>;
      using base::box, base::tv, base::input, base::seed, base::step;
      using base::pick, base::chance, base::key;

      model_session(unsigned seed_, std::string const& initial)
       : base{seed_, initial}
       , model{box->get_text()}
       , limit{get_theme().input_box_text_limit}
      {}

      void run();
      void random_step();
      void edit(int op);

      // The edits. Each sets what the model expects of it.
      void type();
      void erase();
      void cut();
      void paste();
      void enter();
      std::u32string pasted(std::u32string clip) const;
      void replace(int from, int to, std::u32string_view with);

      std::u32string    model;
      std::u32string    expect;
      std::size_t       limit;
      int               a = 0;            // The selection the edit is made
      int               b = 0;            // at: [a, b)
      bool              live = false;     // The box takes the edit
   };

   template <typename Box>
   void model_session<Box>::run()
   {
      auto const n = steps();
      for (step = 0; step != n; ++step)
         random_step();
   }

   template <typename Box>
   void model_session<Box>::random_step()
   {
      this->focus_box();
      auto a0 = box->select_start();
      auto b0 = box->select_end();
      a = std::min(a0, b0);
      b = std::max(a0, b0);
      live = box->is_focus() && a0 != -1;
      expect = model;
      auto op = pick(10);
      this->last = "op " + std::to_string(op);
      edit(op);

      this->sometimes_redraw();
      this->check_invariants();
      INFO("seed " << seed << " step " << step << " op " << op
         << " select " << a0 << ", " << b0
         << " before \"" << to_utf8(model) << "\"");
      REQUIRE(to_utf8(box->get_text()) == to_utf8(expect));
      model = expect;
   }

   template <typename Box>
   void model_session<Box>::edit(int op)
   {
      switch (op)
      {
         case 0: case 1: case 2: type(); break;
         case 3:  erase(); break;
         case 4:  cut(); break;
         case 5:  paste(); break;
         case 6:  enter(); break;
         default: this->navigate(); break;
      }
   }

   template <typename Box>
   void model_session<Box>::replace(
      int from, int to, std::u32string_view with)
   {
      expect = model.substr(0, from);
      expect += with;
      expect += model.substr(to);
   }

   template <typename Box>
   void model_session<Box>::type()
   {
      char32_t c = this->pick_char();
      tv.view_.text(text_info{uint32_t(c), 0});
      if (live && !(input && a == b && model.size() >= limit))
         replace(a, b, std::u32string(1, c));
   }

   // Backspace or delete.
   template <typename Box>
   void model_session<Box>::erase()
   {
      bool forward = chance(50);
      key(forward? key_code::_delete : key_code::backspace);
      if (!live)
         return;
      if (a != b)
         replace(a, b, U"");
      else if (forward && a < int(model.size()))
         replace(a, a + 1, U"");
      else if (!forward && a > 0)
         replace(a - 1, a, U"");
   }

   template <typename Box>
   void model_session<Box>::cut()
   {
      key(key_code::x, mod_action);
      if (live && a != b)
         replace(a, b, U"");
   }

   template <typename Box>
   void model_session<Box>::paste()
   {
      this->fill_clipboard();
      auto clip = to_utf32(clipboard_text());
      key(key_code::v, mod_action);
      if (live && !(input && clip.empty()))
         replace(a, b, pasted(std::move(clip)));
   }

   // What a paste of `clip` puts in the box: an input box takes its first
   // line, as far as the text limit allows.
   template <typename Box>
   std::u32string model_session<Box>::pasted(std::u32string clip) const
   {
      if (!input)
         return clip;
      auto nl = clip.find_first_of(U"\r\n");
      if (nl != std::u32string::npos)
         clip.resize(nl);
      auto kept = model.size() - (b - a);
      auto room = (kept < limit)? limit - kept : 0;
      if (clip.size() > room)
         clip.resize(room);
      return clip;
   }

   template <typename Box>
   void model_session<Box>::enter()
   {
      if (!input || chance(10))
         key(key_code::enter);
      if (live && !input)
         replace(a, b, U"\n");
   }

   // A history session: random edits and navigation mixed with undo and
   // redo, then undo to the start and redo to the end.
   template <typename Box>
   struct history_session : session<Box>
   {
      using base = session<Box>;
      using base::box, base::tv, base::step, base::pick, base::key;
      using base::base;

      void run();
      void random_step();
      void undo_and_redo_all(std::string const& start);
   };

   template <typename Box>
   void history_session<Box>::run()
   {
      auto const n = steps();
      auto const start = to_utf8(box->get_text());
      for (step = 0; step != n; ++step)
      {
         this->focus_box();
         random_step();
         this->sometimes_redraw();
         this->check_invariants();
      }
      undo_and_redo_all(start);
      this->redraw();
   }

   template <typename Box>
   void history_session<Box>::random_step()
   {
      switch (pick(12))
      {
         case 0: case 1: case 2:
            tv.view_.text(text_info{uint32_t(this->pick_char()), 0});
            break;
         case 3:
            key(this->chance(50)? key_code::_delete : key_code::backspace);
            break;
         case 4:
            key(key_code::x, mod_action);
            break;
         case 5:
            this->fill_clipboard();
            key(key_code::v, mod_action);
            break;
         case 6:
            if (!base::input)
               key(key_code::enter);
            break;
         case 7:
            key(key_code::z, mod_action);
            break;
         case 8:
            key(key_code::z, mod_action | mod_shift);
            break;
         default:
            this->navigate();
            break;
      }
   }

   // Undo to the start, then redo as many steps, back to the end. (The
   // redo stack may already hold steps undone in the session; those are
   // past the end.)
   template <typename Box>
   void history_session<Box>::undo_and_redo_all(std::string const& start)
   {
      auto const end = to_utf8(box->get_text());
      int undone = 0;
      while (tv.view_.undo())
      {
         ++undone;
         this->check_invariants();
      }
      INFO("seed " << this->seed);
      CHECK(to_utf8(box->get_text()) == start);

      for (int i = 0; i != undone; ++i)
      {
         REQUIRE(tv.view_.redo());
         this->check_invariants();
      }
      CHECK(to_utf8(box->get_text()) == end);
   }

   // Two text boxes in one view, one above the other, and random steps
   // across them.
   struct two_boxes
   {
      explicit two_boxes(unsigned seed);

      void click_on(float y);
      void random_step();

      using box_ptr = std::shared_ptr<basic_text_box>;

      box_ptr        top = share(basic_text_box("top text"));
      box_ptr        bottom = share(basic_text_box("bottom text"));
      test_view      tv{extent{240, 140}, 1};
      std::mt19937   rng;
   };

   two_boxes::two_boxes(unsigned seed)
    : rng{seed}
   {
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
      headless::open(tv.view_);
#endif
      tv.view_.content(
         margin({10, 10, 10, 10},
            vtile(vsize(50, hold(top)), vsize(50, hold(bottom)))),
         box(rgba(0, 0, 0, 255))
      );
      tv.view_.layout();
      tv.draw();
   }

   void two_boxes::click_on(float y)
   {
      tv.view_.click(mouse({20, y}, true, 1, 0));
      tv.view_.click(mouse({20, y}, false, 1, 0));
   }

   void two_boxes::random_step()
   {
      auto pick = [this](int n)
      {
         return std::uniform_int_distribution<int>{0, n - 1}(rng);
      };
      auto key = [this](key_code k, int mods)
      {
         tv.view_.key(key_info{k, key_action::press, mods});
      };
      switch (pick(8))
      {
         case 0: click_on(20); break;
         case 1: click_on(75); break;
         case 2: case 3: case 4:
         {
            char32_t c = typed[pick(int(std::size(typed)))];
            tv.view_.text(text_info{uint32_t(c), 0});
            break;
         }
         case 5:  key(key_code::backspace, 0); break;
         case 6:  key(key_code::z, mod_action); break;
         default: key(key_code::z, mod_action | mod_shift); break;
      }
   }
}

TEST_CASE("text box: random edits match the model", "[text_stress]")
{
   char const* const text =
      "The quick brown fox\njumps over\n\nthe lazy dog.";
   for (unsigned seed : {1u, 2u, 3u})
      model_session<basic_text_box>{seed, text}.run();
   model_session<basic_text_box>{4u, ""}.run();
}

TEST_CASE("input box: random edits match the model", "[text_stress]")
{
   for (unsigned seed : {11u, 12u, 13u})
      model_session<basic_input_box>{seed, "Ada Lovelace"}.run();
   model_session<basic_input_box>{14u, ""}.run();
}

TEST_CASE("input box: random edits at a small text limit", "[text_stress]")
{
   restore_theme guard;
   theme t;
   t.input_box_text_limit = 12;
   set_theme(t);
   for (unsigned seed : {21u, 22u})
      model_session<basic_input_box>{seed, "abc"}.run();
}

TEST_CASE("text box: undo and redo across a random session", "[text_stress]")
{
   for (unsigned seed : {31u, 32u, 33u})
   {
      history_session<basic_text_box>{
         seed, "Some text to edit,\nover two lines."}.run();
   }
}

TEST_CASE("input box: undo and redo across a random session"
 , "[text_stress]")
{
   for (unsigned seed : {41u, 42u})
      history_session<basic_input_box>{seed, "start"}.run();
}

TEST_CASE("two text boxes share the view's undo history", "[text_stress]")
{
   // Edits in two boxes, the focus moving between them, typing left in
   // progress in one while the other is edited. Undoing every step must
   // give back both starting texts, and redoing every step both final ones.
   for (unsigned seed : {51u, 52u, 53u})
   {
      two_boxes f{seed};
      for (int step = 0; step != steps() / 5; ++step)
         f.random_step();

      auto const top_end = f.top->get_utf8();
      auto const bottom_end = f.bottom->get_utf8();

      int undone = 0;
      while (f.tv.view_.undo())
         ++undone;
      INFO("seed " << seed);
      CHECK(f.top->get_utf8() == "top text");
      CHECK(f.bottom->get_utf8() == "bottom text");

      for (int i = 0; i != undone; ++i)
         REQUIRE(f.tv.view_.redo());
      CHECK(f.top->get_utf8() == top_end);
      CHECK(f.bottom->get_utf8() == bottom_end);
   }
}

TEST_CASE("text box: long text", "[text_stress]")
{
   // A text of many paragraphs and one very long line, edited at the
   // start, the middle and the end.
   std::string text;
   for (int i = 0; i != 400; ++i)
      text += "Line " + std::to_string(i) + " of a long text.\n";
   text += std::string(5000, 'x');

   auto box = share(basic_text_box(text));
   test_view tv{extent{240, 140}, 1};
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
   headless::open(tv.view_);
#endif
   put_in_view(tv, box);
   tv.view_.layout();
   tv.draw();
   focus(tv, box);
   REQUIRE(box->is_focus());
   bool const clip = clipboard_works();     // the cut is pasted back

   auto size = int(box->get_text().size());
   for (int pos : {0, size / 2, size})
   {
      box->select_start(pos);
      box->select_end(pos);
      tv.view_.text(text_info{U'#', 0});
      tv.view_.key(key_info{key_code::down, key_action::press, 0});
      tv.view_.key(key_info{key_code::end, key_action::press, mod_shift});
      tv.view_.key(key_info{key_code::x, key_action::press, mod_action});
      tv.view_.key(key_info{key_code::v, key_action::press, mod_action});
      tv.view_.layout();
      tv.draw();
   }
   if (clip)
      CHECK(int(box->get_text().size()) == size + 3);

   box->select_all();
   tv.view_.key(key_info{key_code::backspace, key_action::press, 0});
   CHECK(box->get_text().empty());
   tv.view_.layout();
   tv.draw();
}

TEST_CASE("text box: characters outside Unicode", "[text_stress]")
{
   // A host may hand over a UTF-16 surrogate half, as Windows does for a
   // character outside the basic plane, or a value past U+10FFFF. Neither
   // is a character; the box must stay sound.
   auto box = share(basic_text_box("ab"));
   test_view tv{extent{240, 140}, 1};
#if defined(ELEMENTS_HOST_UI_LIBRARY_HEADLESS)
   headless::open(tv.view_);
#endif
   put_in_view(tv, box);
   tv.view_.layout();
   tv.draw();
   focus(tv, box);
   REQUIRE(box->is_focus());

   uint32_t const outside[] = {
      0xD83Du, 0xDE00u, 0x110000u, 0xFFFFFFFFu, 0xDE00u, 0xD83Du
   };
   for (uint32_t cp : outside)
   {
      INFO("codepoint " << cp);
      CHECK_NOTHROW(tv.view_.text(text_info{cp, 0}));
      CHECK(to_utf32(box->get_utf8()) == std::u32string{box->get_text()});
   }
   tv.view_.layout();
   tv.draw();

   // The halves of a pair, one after the other, are one character; halves
   // without a partner, and values past U+10FFFF, are dropped.
   std::u32string t{box->get_text()};
   CHECK(t.size() == 3);
   CHECK(t.find(U'\U0001F600') != std::u32string::npos);
}
