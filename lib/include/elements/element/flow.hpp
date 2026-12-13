/*=============================================================================
   Copyright (c) 2016-2023 Joel de Guzman

   Distributed under the MIT License [ https://opensource.org/licenses/MIT ]
=============================================================================*/
#if !defined(ELEMENTS_FLOW_SEPTEMBER_23_2016)
#define ELEMENTS_FLOW_SEPTEMBER_23_2016

#include <elements/element/composite.hpp>
#include <elements/element/tile.hpp>
#include <functional>
#include <vector>

namespace cycfi::elements
{
   // Where items sit in a row with space to spare. `full` spreads the
   // spare space between them, except in the last row, which is `left`,
   // as the last line of a justified paragraph.
   enum class justify { left, right, center, full };

   /**
    * \class flowable_container
    *
    * \brief
    *    A container of elements that extends the `storage` class, adding
    *    behavior to handle elements in a flow layout.
    *
    *    `flowable_container` allows elements to flow and be positioned based
    *    on available space (like text in a paragraph). The class includes
    *    functions for breaking elements into rows/lines and recomputing the
    *    layout when needed.
    */
   class flowable_container : public storage
   {
   public:

      void                    break_lines(
                                 std::vector<element_ptr>& rows
                               , basic_context const& ctx
                               , float width
                              );

      virtual float           width_of(size_t index, basic_context const& ctx) const;
      virtual element_ptr     make_row(size_t first, size_t last);

      void                    reflow();
      bool                    needs_reflow() const;
      void                    reflow_done();

   private:

      bool                    _reflow = true;
   };

   using flow_composite = vector_composite<flowable_container>;

   /**
    * \class flow_element
    *
    * \brief
    *    A GUI element that extends `vector_composite<vtile_element>` class
    *    and provides behaviour for flowing elements.
    *
    *    `flow_element`'s instances are constructed with a reference to a
    *    `flowable_container` and use its data to manage their own layouts.
    */
   class flow_element : public vector_composite<vtile_element>
   {
   public:

      using base_type = vector_composite<vtile_element>;

                              flow_element(
                                 flowable_container& flowable_
                               , justify justify_ = justify::left
                              )
                               : _flowable(flowable_)
                               , _justify(justify_)
                              {}

      view_limits             limits(basic_context const& ctx) const override;
      void                    layout(context const& ctx) override;
      std::string             class_name() const override;

      // The rows; none while the container's size differs from the size
      // the rows were built from.
      std::size_t             size() const override;

      // Where the items sit in each row. They keep their natural widths,
      // whether or not they could stretch.
      justify                 justification() const { return _justify; }
      void                    justification(justify j);

      // Selection and insertion are in the container's indices. A point
      // finds its row, then its place in the row, as a caret in text.
      storage const&          items() const override;
      rect                    item_bounds(
                                 context const& ctx, std::size_t index
                              ) const override;
      insertion               insertion_at(
                                 context const& ctx, point p
                              ) const override;
      insertion               insertion_of(
                                 context const& ctx, std::size_t index
                              ) const override;

   private:

      using indices_type = std::vector<std::size_t>;

      // The rows are stale when the container is marked for reflow, or when
      // its size changed since the rows were built.
      bool                    stale() const;
      std::size_t             row_of(std::size_t index) const;

      flowable_container&     _flowable;
      std::size_t             _flowable_size = 0;
      justify                 _justify;

      // The first item of each row, then the number of items.
      indices_type            _first;
   };

   /**
    * \brief
    *    Helper function that creates a `flow_element` instance.
    *
    * \param flowable_
    *    A reference to the `flowable_container` that will be used to manage
    *    the flow layouts.
    *
    * \returns
    *    A `flow_element` instance configured with the given
    *    `flowable_container`.
    */
   inline auto flow(
      flowable_container& flowable_
    , justify justify_ = justify::left
   )
   {
      return flow_element{flowable_, justify_};
   }

   //--------------------------------------------------------------------------
   // Inlines
   //--------------------------------------------------------------------------

   inline void flowable_container::reflow()
   {
      _reflow = true;
   }

   inline bool flowable_container::needs_reflow() const
   {
      return _reflow;
   }

   inline void flowable_container::reflow_done()
   {
      _reflow = false;
   }
}

#endif
