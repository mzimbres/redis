/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#ifndef BOOST_REDIS_RESP3_PARSER_HPP
#define BOOST_REDIS_RESP3_PARSER_HPP

#define BOOST_REDIS_USE_EXPERIMENTAL_PARSER

#ifdef BOOST_REDIS_USE_EXPERIMENTAL_PARSER
#include <boost/redis/resp3/experimental/parser.hpp>
#else
#include <boost/redis/resp3/deprecated/parser.hpp>
#endif

namespace boost::redis::resp3 {

#ifdef BOOST_REDIS_USE_EXPERIMENTAL_PARSER
using parser = experimental::parser;
#else
using parser = deprecated::parser;
#endif

}  // namespace boost::redis::resp3

#endif  // BOOST_REDIS_RESP3_PARSER_HPP
