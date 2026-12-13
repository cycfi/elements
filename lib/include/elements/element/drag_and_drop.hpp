/*=============================================================================
   Copyright (c) 2016-2020 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#if !defined(ELEMENTS_DRAG_AND_DROP_OCTOBER_11_2023)
#define ELEMENTS_DRAG_AND_DROP_OCTOBER_11_2023

#include <elements/element/proxy.hpp>
#include <elements/element/tracker.hpp>
#include <elements/element/floating.hpp>
#include <elements/element/selection.hpp>
#include <elements/support/payload.hpp>
#include <elements/support/undo_anchor.hpp>
#include <chrono>
#include <functional>
#include <set>
#include <utility>
#include <vector>

namespace cycfi::elements
{
   // forward declarations
   class composite_base;

   /**
    * \class drop_receiver
    *
    * \brief
    *    A proxy class responsible for managing the drop-receiver side of the
    *    drag-and-drop functionality.
    */
   class drop_receiver : public proxy_base
   {
   public:

      using base_type = proxy_base;
      using mime_types = std::set<std::string>;

                              drop_receiver(std::initializer_list<std::string> mime_types_);
      bool                    wants_control() const override;
      void                    prepare_subject(context& ctx) override;
      void                    track_drop(context const& ctx, drop_info const& info, cursor_tracking status) override;
      bool                    drop(context const& ctx, drop_info const& info) override;
      mime_types              drop_types() const override;

      bool                    is_tracking() const     { return _is_tracking; }
      bool                    accepts(drop_info const& info) const;
      mime_types const&       get_mime_types() const  { return _mime_types; }
      mime_types&             get_mime_types()        { return _mime_types; }
      std::string             class_name() const override;

   private:

      bool                    _is_tracking = false;
      mime_types              _mime_types;
   };

   /**
    * \class drop_box_element
    *
    * \brief
    *    A GUI element that inherits from `drop_receiver`, a proxy class
    *    designed to handle and process drop operations.
    *
    *    The `drop_receiver` accepts in an initializer list of MIME type
    *    strings that the specifies payloads that it can accept. While
    *    interacting with the user on a drag and drop operation, the
    *    `drop_box_element` class provides a visual cue indicating that the
    *    element is receptive to the payload.
    *
    *    An `on_drop` callback function is called on a successful drop
    *    operation when the user releases the payload onto the element. This
    *    client-supplied callback should return `true` if it wants to accept
    *    the drop. The default lambda function returns false, indicating that
    *    the the drop was not successful.
    */
   class drop_box_element : public drop_receiver
   {
   public:

      using base_type = drop_receiver;
      using on_drop_function = std::function<bool(drop_info const& info)>;

                              drop_box_element(std::initializer_list<std::string> mime_types_);
      void                    draw(context const& ctx) override;
      element*                hit_test(context const& ctx, point p, bool leaf, bool control) override;
      bool                    drop(context const& ctx, drop_info const& info) override;
      std::string             class_name() const override;

      on_drop_function        on_drop = [](drop_info const& /*info*/){ return false; };
   };

   /**
    * \brief
    *    Function for adding `drop_box_element` functionality to a supplied
    *    subject.
    *
    * \tparam Subject
    *    The subject element type which must satisfy the `Element` concept.
    *
    * \param subject
    *    The subject.
    *
    * \param mime_types
    *    An initializer list of MIME type strings that the `drop_box_element`
    *    should recognise and accept in drag-and-drop operations.
    *
    * \returns
    *    A `drop_box_element` proxy over the subject.
    */
   template <concepts::Element Subject>
   inline proxy<remove_cvref_t<Subject>, drop_box_element>
   drop_box(Subject&& subject, std::initializer_list<std::string> mime_types)
   {
      return {std::forward<Subject>(subject), mime_types};
   }

   /**
    * \class drop_inserter_element
    *
    * \brief
    *    A specialized drag-and-drop receiver proxy that handles the
    *    insertion of payloads into a list, as well as drag and drop
    *    operations within the list, including items selection, moving
    *    selections, and erasing selections.
    *
    *    The `drop_inserter_element` extends the `drop_receiver` class,
    *    providing capabilities to handle precise drop-and-drop operations.
    *    The class can accept certain MIME data types and allows for advanced
    *    interactions including ability to move and erase entries, and handle
    *    selections. Client-supplied callback functions allow external
    *    application data to synchronize with the GUI list representation.
    *
    * \var on_drop_function on_paste
    *    The callback that inserts a payload's items at an index: on a
    *    paste, a drop from outside, and an undone erase. It returns true
    *    if it took them. Unset, on_drop is called instead.
    *
    * \var on_drop_function on_drop
    *    Deprecated: the older name of on_paste, called when on_paste is
    *    unset.
    *
    * \var on_move_function on_move
    *    The callback that gets invoked when items in the list need to be
    *    moved.
    *
    * \var on_delete_function on_erase
    *    The callback that gets invoked when items in the list need to be
    *    erased.
    *
    * \var on_select_function on_select
    *    The callback that gets invoked when a selection is made in the list.
    *
    * \var on_copy_function on_copy
    *    The callback that turns items into a payload, the mirror of
    *    on_paste: on a copy or cut, and on an erase, to keep the items
    *    for undo. Unset, copy and cut do nothing, and erases and drops
    *    are not undoable. Moves are, with or without it.
    *
    *    With any of on_paste, on_place, on_context or on_activate set, the
    *    inserter also keeps an insertion point, a gap index, as a text
    *    editor keeps a caret: see insertion_point(). Over the gap where a
    *    click would place it, the cursor is a crosshair: see hover_pos().
    */
   // The copies and moves the compiler writes for the class touch the
   // deprecated on_drop; only an app's own use of it should warn.
#if defined(_MSC_VER)
# pragma warning(push)
# pragma warning(disable: 4996)
#else
# pragma GCC diagnostic push
# pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif
   class drop_inserter_element : public drop_receiver
   {
   public:

      using base_type = drop_receiver;
      using indices_type = std::vector<std::size_t>;
      using on_drop_function = std::function<bool(drop_info const& info, std::size_t ix)>;
      using on_move_function = std::function<void(std::size_t pos, indices_type const& indices)>;
      using on_delete_function = std::function<void(indices_type const& indices)>;
      using on_select_function = std::function<void(indices_type const& indices, std::size_t latest)>;
      using on_copy_function =
         std::function<payload(indices_type const& indices)>;
      using on_place_function = std::function<void(int index)>;
      using on_context_function =
         std::function<void(std::size_t index, point p)>;
      using on_activate_function = std::function<void(std::size_t index)>;

      // How the selection is drawn. region: one fill over each run of
      // adjacent selected items, the spaces between them included, as a
      // text editor draws a selection across words and lines. item_outline:
      // a border around each selected item. item_fill: each item filled.
      enum class highlight_style { region, item_outline, item_fill };

      // The selection's shapes, in the items' coordinates: each selected
      // item's bounds, and the region rectangles of each run.
      struct highlight_shapes
      {
         std::vector<rect>    items;
         std::vector<rect>    regions;
      };

      using on_draw_selection_function =
         std::function<void(context const& ctx, highlight_shapes const&)>;

                              drop_inserter_element(std::initializer_list<std::string> mime_types_);

      void                    draw(context const& ctx) override;
      void                    track_drop(context const& ctx, drop_info const& info, cursor_tracking status) override;
      bool                    drop(context const& ctx, drop_info const& info) override;
      element*                hit_test(
                                 context const& ctx, point p
                               , bool leaf, bool control
                              ) override;
      bool                    click(context const& ctx, mouse_button btn) override;
      bool                    key(context const& ctx, key_info k) override;
      bool                    cursor(
                                 context const& ctx, point p
                               , cursor_tracking status
                              ) override;
      bool                    wants_focus() const override { return true; }
      void                    begin_focus(focus_request req) override;
      bool                    end_focus() override;

      [[deprecated("Use on_paste")]]
      on_drop_function        on_drop = [](drop_info const&, std::size_t){ return false; };
      on_move_function        on_move = [](std::size_t, indices_type const&){};
      on_delete_function      on_erase = [](indices_type const&){};
      on_select_function      on_select = [](indices_type const&, std::size_t){};
      on_copy_function        on_copy;
      on_drop_function        on_paste;

      // The insertion point's callbacks, each with its gap index. A click
      // on a gap, the arrows or Enter place it, and the selection and the
      // insertion point clear each other. on_place: placed or moved, -1
      // when cleared. on_context: a right click on a gap, with the point,
      // after placing it there. on_activate: a double click on a gap, or
      // Enter with it placed.
      on_place_function       on_place;
      on_context_function     on_context;
      on_activate_function    on_activate;

      // The selection's look; on_draw_selection, if set, draws it instead,
      // under the items. The items themselves draw no highlight.
      highlight_style         highlight = highlight_style::region;
      on_draw_selection_function on_draw_selection;

      int                     insertion_pos() const { return _insertion_pos; }
      int                     insertion_point() const;
      int                     hover_pos() const { return _hover_pos; }
      bool                    has_insertion_point() const;
      void                    move(indices_type const& indices);
      void                    erase(indices_type const& indices);
      std::string             class_name() const override;

      // The selection to the clipboard; cut erases it too, and paste
      // drops what the clipboard holds after it. Cut and paste are
      // undoable, as the gestures are, on the view's undo stack.
      bool                    copy() const;
      bool                    cut(view& v);
      bool                    paste(view& v);

      // Inserts the payload's items at `ix` through on_paste, as a paste
      // there: one insert for a menu, a palette's drop and a paste.
      bool                    insert(
                                 view& v, payload const& pl, std::size_t ix
                              );

      // Ends the undo steps of this inserter: call it when the data
      // changes other than through it.
      void                    clear_undo();

      // Scrolls the insertion point, or the selection, into view at the
      // next draw, when the layout is current, as the text box does.
      void                    scroll_into_view() { _scroll_into_view = true; }

   private:

      friend class draggable_element;

      // The selection and the insertion point, as an undo step restores
      // them.
      struct selection_state
      {
         indices_type         indices;
         int                  start = -1;
         int                  end = -1;
         int                  insertion = -1;
      };

      bool                    edit_key(context const& ctx, key_info k);
      bool                    gap_at(
                                 context const& ctx, point p, std::size_t& ix
                              );
      bool                    gap_click(context const& ctx, mouse_button btn);
      bool                    shift_click(context const& ctx, mouse_button btn);
      int                     gap_anchor() const;
      void                    select_gaps(
                                 context const& ctx, int anchor, int active
                              );
      bool                    caret_key(context const& ctx, key_info k);
      void                    move_caret(
                                 context const& ctx, int dir, bool extend
                              );
      void                    place(context const& ctx, int ix);
      void                    place(int ix);
      void                    end_insertion();
      void                    show(context const& ctx);
      void                    draw_selection(context const& ctx);
      bool                    insert_at(
                                 context const& ctx, drop_info const& info
                               , std::size_t ix
                              );
      bool                    replace(
                                 context const& ctx, drop_info const& info
                               , selection_state const& before
                              );
      void                    restore(
                                 indices_type const& indices
                               , std::vector<payload> const& saved
                              );
      bool                    paste_items(
                                 drop_info const& info, std::size_t ix
                              );
      bool                    erases() const;
      bool                    copy(indices_type const& indices) const;
      bool                    paste(context const& ctx);
      bool                    drop_items(
                                 context const& ctx, drop_info const& info
                               , std::size_t ix, std::size_t& added
                              );
      void                    let_go_focus(indices_type const& indices);
      void                    apply_move(
                                 std::size_t pos, indices_type const& indices
                              );
      void                    apply_erase(indices_type const& indices);
      std::size_t             item_count(basic_context const& ctx) const;
      selection_state         selection() const;
      void                    select(
                                 context const& ctx, selection_state const& s
                              );

      // The gestures, each recorded as an undo step.
      void                    move_step(view& v, indices_type const& indices);
      void                    erase_step(view& v, indices_type const& indices);

      void                    add_move_undo(
                                 view& v, std::size_t pos, indices_type indices
                               , selection_state before, selection_state after
                              );
      void                    add_erase_undo(
                                 view& v, indices_type indices
                               , std::vector<payload> saved
                               , selection_state before, selection_state after
                              );
      void                    add_drop_undo(
                                 view& v, drop_info info, std::size_t ix
                               , std::size_t n
                               , selection_state before, selection_state after
                              );
      void                    add_replace_undo(
                                 view& v, indices_type indices
                               , std::vector<payload> saved
                               , drop_info info, std::size_t ix, std::size_t n
                               , selection_state before, selection_state after
                              );

      int                     _insertion_pos = -1;
      bool                    _scroll_into_view = false;
      int                     _insertion_point = -1;
      int                     _hover_pos = -1;
      cursor_type             _shown_cursor = cursor_type::arrow; // none
      bool                    _shift = false;     // held, as keys tell

      // After an edit or a scroll, the items move under a still cursor:
      // no hover until then, or it would show a gap the user never
      // pointed at.
      using clock_type = std::chrono::steady_clock;
      clock_type::time_point  _hover_quiet_until;
      void                    quiet_hover();
      bool                    _focus = false;
      bool                    _gap_click = false;

      // The ends of a selection the shift arrows made, in gaps: kept, as
      // the selection's items cannot tell which end moves.
      int                     _anchor_gap = -1;
      int                     _active_gap = -1;
      undo_anchor<drop_inserter_element> _anchor{this};
   };
#if defined(_MSC_VER)
# pragma warning(pop)
#else
# pragma GCC diagnostic pop
#endif

   // The insertion point's gap index, or -1 for none.
   inline int drop_inserter_element::insertion_point() const
   {
      return _insertion_point;
   }

   namespace detail
   {
      // The moves that undo move_indices(v, pos, indices), each a position
      // and indices as move_indices takes them: one for each run of
      // consecutive indices, back to where the run was. `indices` sorted,
      // `pos` no more than the size of `v`.
      using move_type = std::pair<std::size_t, std::vector<std::size_t>>;
      std::vector<move_type> inverse_moves(
         std::size_t pos, std::vector<std::size_t> const& indices);

      template <concepts::Element Subject>
      inline proxy<remove_cvref_t<Subject>, drop_inserter_element>
      make_drop_inserter(Subject&& subject, std::initializer_list<std::string> mime_types)
      {
         return {std::forward<Subject>(subject), mime_types};
      }
   }

   /**
    * \brief
    *    Create a `drop_inserter` proxy which is capable of handling
    *    drag-and-drop payloads into a list for a specified subject.
    *
    * \tparam Subject
    *    The subject element type which must satisfy the `Element` concept.
    *
    * \param subject
    *    The subject. This is expected to contain a list type element, but is
    *    not enforced.
    *
    * \param mime_types
    *    An initializer list of MIME type strings that the `drop_inserter`
    *    should recognize and accept in drag-and-drop operations.
    *
    * \returns
    *    A `drop_inserter` proxy that is capable of handling the insertion of
    *    drag-and-drop payloads into a list.
    */
   template <concepts::Element Subject>
   auto drop_inserter(Subject&& subject, std::initializer_list<std::string> mime_types)
   {
      return
         detail::make_drop_inserter(
            selection_list(std::forward<Subject>(subject))
          , mime_types
         );
   }

   /**
    * \class draggable_element
    *
    * \brief
    *    A proxy that allows a given element to be selectable and draggable.
    *
    *    `draggable_element` extends both the `tracker<proxy_base>` and
    *    `selectable` classes, making the wrapped element both draggable and
    *    selectable. The dragging operation renders an image of the wrapped
    *    element that follows the cursor during the drag.
    */
   class draggable_element : public tracker<proxy_base>, public selectable
   {
   public:

                              draggable_element() = default;
                              draggable_element(draggable_element const& rhs);
                              draggable_element(draggable_element&& rhs) = default;
                              ~draggable_element();

      view_limits             limits(basic_context const& ctx) const override;
      void                    draw(context const& ctx) override;
      element*                hit_test(context const& ctx, point p, bool leaf, bool control) override;
      bool                    key(context const& ctx, key_info k) override;
      bool                    wants_focus() const override { return true; }

      bool                    is_selected() const override;
      void                    select(bool state) override;
      std::string             class_name() const override;

   private:

      void                    begin_tracking(context const& ctx, tracker_info& track_info) override;
      void                    keep_tracking(context const& ctx, tracker_info& track_info) override;
      void                    end_tracking(context const& ctx, tracker_info& track_info) override;

      using drag_image_ptr = std::shared_ptr<floating_element>;

      bool                    _selected = false;
      drag_image_ptr          _drag_image;

      // False once the element is gone, for the drag image step posted
      // at the press.
      std::shared_ptr<bool>   _alive = std::make_shared<bool>(true);
   };

   /**
    * \brief
    *    Create a draggable element proxy.
    *
    * \tparam Subject
    *    The element type which must satisfy the `Element` concept.
    *
    * \param subject
    *    The `Subject` that needs to be treated as draggable.
    *
    * \returns
    *    A `proxy` object that wraps the `Subject` and treats it as a
    *    `draggable_element`.
    */
   template <concepts::Element Subject>
   inline proxy<remove_cvref_t<Subject>, draggable_element>
   draggable(Subject&& subject)
   {
      return {std::forward<Subject>(subject)};
   }

   /**
    * \brief
    *    Checks if the draggable element is selected.
    *
    * \returns
    *    `true` if selected, `false` otherwise.
    */
   inline bool draggable_element::is_selected() const
   {
      return _selected;
   }

   /**
    * \brief
    *    Sets the selected state of the draggable element.
    *
    * \param state_
    *    The new selected state (`true`==selected and `false` otherwise).
    */
   inline void draggable_element::select(bool state_)
   {
      _selected = state_;
   }
}

#endif
