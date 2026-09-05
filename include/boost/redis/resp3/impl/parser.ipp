/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/error.hpp>
#include <boost/redis/resp3/parser.hpp>

#include <boost/assert.hpp>

#include <charconv>
#include <cstddef>
#include <limits>
#include <algorithm>

namespace boost::redis::resp3 {
namespace deprecated
{

template <class Int>
void to_int(Int& i, std::string_view sv, system::error_code& ec)
{
   auto const res = std::from_chars(sv.data(), sv.data() + std::size(sv), i);
   if (res.ec != std::errc())
      ec = error::not_a_number;
}

parser::parser() { reset(); }

void parser::reset()
{
   depth_ = 0;
   sizes_ = default_sizes;
   bulk_length_ = default_bulk_length;
   bulk_ = type::invalid;
   consumed_ = 0;
}

std::size_t parser::get_consumed() const noexcept { return consumed_; }

bool parser::done() const noexcept
{
   return depth_ == 0 && bulk_ == type::invalid && consumed_ != 0;
}

void parser::commit_elem() noexcept
{
   --sizes_[depth_];
   while (sizes_[depth_] == 0) {
      --depth_;
      --sizes_[depth_];
   }
}

auto parser::consume(std::string_view view, system::error_code& ec) noexcept -> parser::result
{
   switch (bulk_) {
      case type::invalid:
      {
         auto const pos = view.find(sep, consumed_);
         if (pos == std::string::npos)
            return {};  // Needs more data to proceeed.

         auto const t = to_type(view.at(consumed_));
         auto const content = view.substr(consumed_ + 1, pos - 1 - consumed_);
         auto const ret = consume_impl(t, content, ec);
         if (ec)
            return {};

         consumed_ = pos + 2;
         if (!bulk_expected())
            return ret;
      }
         [[fallthrough]];

      default:  // Handles bulk.
      {
         auto const span = bulk_length_ + 2;
         if ((std::size(view) - consumed_) < span)
            return {};  // Needs more data to proceeed.

         auto const bulk_view = view.substr(consumed_, bulk_length_);
         node_type const ret = {bulk_, 0, depth_, bulk_view};
         bulk_ = type::invalid;
         commit_elem();

         consumed_ += span;
         return ret;
      }
   }
}

auto parser::consume_impl(type t, std::string_view elem, system::error_code& ec)
   -> parser::node_type
{
   BOOST_ASSERT(!bulk_expected());

   node_type ret;
   switch (t) {
      case type::streamed_string_part:
      {
         to_int(bulk_length_, elem, ec);
         if (ec)
            return {};

         if (bulk_length_ == 0) {
            ret = {type::streamed_string_part, 0, depth_, {}};
            sizes_[depth_] = 1;  // We are done.
            bulk_ = type::invalid;
            commit_elem();
         } else {
            bulk_ = type::streamed_string_part;
         }
      } break;
      case type::blob_error:
      case type::verbatim_string:
      case type::blob_string:
      {
         if (elem.at(0) == '?') {
            // NOTE: This can only be triggered with blob_string.
            // Trick: A streamed string is read as an aggregate of
            // infinite length. When the streaming is done the server
            // is supposed to send a part with length 0.
            sizes_[++depth_] = (std::numeric_limits<std::size_t>::max)();
            ret = {type::streamed_string, 0, depth_, {}};
         } else {
            to_int(bulk_length_, elem, ec);
            if (ec)
               return {};

            bulk_ = t;
         }
      } break;
      case type::boolean:
      {
         if (std::empty(elem)) {
            ec = error::empty_field;
            return {};
         }

         ret = {t, 0, depth_, elem};

         if (elem.at(0) == 't') {
            ret.aggregate_size = 1;
         } else if (elem.at(0) == 'f') {
            ret.aggregate_size = 0;
         } else {
            ec = error::unexpected_bool_value;
            return {};
         }

         commit_elem();
      } break;
      case type::number:
      {
         if (std::empty(elem)) {
            ec = error::empty_field;
            return {};
         }

         ret = {t, 0, depth_, elem};
         to_int(ret.aggregate_size, elem, ec);
         if (ec)
            return {};

         commit_elem();
      } break;
      case type::doublean:
      case type::big_number:
      {
         if (std::empty(elem)) {
            ec = error::empty_field;
            return {};
         }
      }
         [[fallthrough]];
      case type::simple_error:
      case type::simple_string:
      case type::null:
      {
         ret = {t, 0, depth_, elem};
         commit_elem();
      } break;
      case type::push:
      case type::set:
      case type::array:
      case type::attribute:
      case type::map:
      {
         ret = {t, 0, depth_, {}};
         to_int(ret.aggregate_size, elem, ec);
         if (ec)
            return {};

         if (ret.aggregate_size == 0) {
            commit_elem();
         } else {
            if (depth_ == max_embedded_depth) {
               ec = error::exceeeds_max_nested_depth;
               return {};
            }

            ++depth_;

            sizes_[depth_] = ret.aggregate_size * element_multiplicity(t);
         }
      } break;
      default:
      {
         ec = error::invalid_data_type;
         return {};
      }
   }

   return ret;
}

bool parser::is_parsing() const noexcept
{
   auto const v = depth_ == 0 && sizes_ == default_sizes && bulk_length_ == default_bulk_length &&
                  bulk_ == type::invalid && consumed_ == 0;

   return !v;
}
} // deprecated

namespace experimental
{

parser::parser() { reset(); }

void parser::rewind()
{
   consumed_ = 0;
}

void parser::reset()
{
   depth_ = 0;
   sizes_ = default_sizes;
   consumed_ = 0;
   header_.reset();
}

std::size_t parser::get_consumed() const noexcept { return consumed_; }

bool parser::done() const noexcept
{
   return depth_ == 0 &&
          consumed_ != 0 &&
          header_.empty();
}

void parser::commit_elem() noexcept
{
   --sizes_[depth_];
   while (sizes_[depth_] == 0) {
      --depth_;
      --sizes_[depth_];
   }
}

void parser::on_aggregate(std::size_t len, system::error_code& ec)
{
   if (depth_ == max_embedded_depth) {
      ec = error::exceeeds_max_nested_depth;
      return;
   }

   sizes_[++depth_] = len;
   header_.reset();
}

auto parser::consume(std::string_view view, system::error_code& ec) noexcept -> parser::result
{
   BOOST_ASSERT(view.size() >= consumed_);

   view.remove_prefix(consumed_);

   if (view.size() == 0u)
      return std::nullopt;

   auto ret = header_.write(view, ec);
   if (ec) {
      return {};
   }

   consumed_ += ret.depth;
   ret.depth = depth_;

   // TODO: Move this check into the swith. boolean will exit here if false and
   // in the switch if it is true. This is confusing.
   if (ret.aggregate_size == 0u) {
      commit_elem();
      header_.reset();
      return ret;
   }

   switch (ret.data_type) {
      case type::invalid:
      {
         return std::nullopt;
      } break;
      case type::boolean:
      case type::number:
      {
         commit_elem();
         header_.reset();
      } break;
      case type::array:
      case type::push:
      case type::set:
      {
         on_aggregate(ret.aggregate_size, ec);
      } break;
      case type::map:
      case type::attribute:
      {
         on_aggregate(2UL * ret.aggregate_size, ec);
      } break;

      default: {}
   }

   return ret;
}

bool parser::is_parsing() const noexcept
{
   auto const v = depth_ == 0 &&
                  sizes_ == default_sizes &&
                  consumed_ == 0 &&
                  header_.empty();

   return !v;
}
} // experimental

}  // namespace boost::redis::resp3
