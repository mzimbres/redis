// Converts a JSON document read from stdin to RESP3 and writes it to stdout.
//
// Build (links Boost.JSON):
//    g++ -std=c++17 -O2 json_to_resp3.cpp -lboost_json -o json_to_resp3
//
// Or header-only, without linking: define JSON_TO_RESP3_HEADER_ONLY
//    g++ -std=c++17 -O2 -DJSON_TO_RESP3_HEADER_ONLY json_to_resp3.cpp -o json_to_resp3
//
// Usage:
//    echo '{"a":[1,true,null],"b":"x"}' | ./json_to_resp3

#ifdef JSON_TO_RESP3_HEADER_ONLY
#include <boost/json/src.hpp>
#else
#include <boost/json.hpp>
#endif

#include <charconv>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>

namespace json = boost::json;

void append_blob(char prefix, json::string_view s, std::string& out)
{
   out += prefix;
   out += std::to_string(s.size());
   out += "\r\n";
   out.append(s.data(), s.size());
   out += "\r\n";
}

void to_resp3(json::value const& jv, std::string& out)
{
   switch (jv.kind()) {
   case json::kind::null:
      out += "_\r\n";
      break;
   case json::kind::bool_:
      out += jv.get_bool() ? "#t\r\n" : "#f\r\n";
      break;
   case json::kind::int64:
      out += ':' + std::to_string(jv.get_int64()) + "\r\n";
      break;
   case json::kind::uint64: {
      auto const v = jv.get_uint64();
      auto const max = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
      out += v > max ? '(' : ':'; // Big number if it doesn't fit in int64.
      out += std::to_string(v) + "\r\n";
      break;
   }
   case json::kind::double_: {
      char buf[64];
      auto const r = std::to_chars(buf, buf + sizeof buf, jv.get_double());
      out += ',';
      out.append(buf, r.ptr);
      out += "\r\n";
      break;
   }
   case json::kind::string:
      append_blob('$', jv.get_string(), out);
      break;
   case json::kind::array: {
      auto const& arr = jv.get_array();
      out += '*' + std::to_string(arr.size()) + "\r\n";
      for (auto const& e : arr)
         to_resp3(e, out);
      break;
   }
   case json::kind::object: {
      auto const& obj = jv.get_object();
      out += '%' + std::to_string(obj.size()) + "\r\n";
      for (auto const& kv : obj) {
         append_blob('$', kv.key(), out);
         to_resp3(kv.value(), out);
      }
      break;
   }
   }
}

int main()
{
   try {
      std::string const input{
         std::istreambuf_iterator<char>{std::cin},
         std::istreambuf_iterator<char>{}};

      std::string out;
      to_resp3(json::parse(input), out);
      std::cout << out;
   } catch (std::exception const& e) {
      std::cerr << "Error: " << e.what() << std::endl;
      return 1;
   }
}
