// Copyright (c) 2014-2024, The Monero Project
//
// ==================================================================================
// MYT - A privacy-focused Proof-of-Work cryptocurrency
// Copyright (c) 2026, MYT
//
// This file has been modified for the MYT project.
// Original Monero code preserved above as required by the BSD-3 license.
// ==================================================================================
//
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without modification, are
// permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this list of
//    conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice, this list
//    of conditions and the following disclaimer in the documentation and/or other
//    materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its contributors may be
//    used to endorse or promote products derived from this software without specific
//    prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
// MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL
// THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Parts of this file are originally copyright (c) 2012-2013 The Cryptonote developers
//
// All rights reserved.
// 
// Redistribution and use in source and binary forms, with or without modification, are
// permitted provided that the following conditions are met:
//
// 1. Redistributions of source code must retain the above copyright notice, this list of
//    conditions and the following disclaimer.
//
// 2. Redistributions in binary form must reproduce the above copyright notice, this list
//    of conditions and the following disclaimer in the documentation and/or other
//    materials provided with the distribution.
//
// 3. Neither the name of the copyright holder nor the names of its contributors may be
//    used to endorse or promote products derived from this software without specific
//    prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
// MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL
// THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include <functional>
#include "gtest/gtest.h"
#include "net/http_auth.h"
#include "net/http_client.h"
#include "syncobj.h"
#include "net/http_protocol_handler.h"

#include <boost/algorithm/string/case_conv.hpp>
#include <boost/algorithm/string/predicate.hpp>
#include <boost/algorithm/string/join.hpp>
#include <boost/fusion/adapted/std_pair.hpp>
#include <boost/range/algorithm/find_if.hpp>
#include <boost/range/iterator_range_core.hpp>
#include <boost/spirit/include/karma_char.hpp>
#include <boost/spirit/include/karma_list.hpp>
#include <boost/spirit/include/karma_generate.hpp>
#include <boost/spirit/include/karma_right_alignment.hpp>
#include <boost/spirit/include/karma_sequence.hpp>
#include <boost/spirit/include/karma_string.hpp>
#include <boost/spirit/include/karma_uint.hpp>
#include <boost/spirit/include/qi_alternative.hpp>
#include <boost/spirit/include/qi_char.hpp>
#include <boost/spirit/include/qi_char_class.hpp>
#include <boost/spirit/include/qi_difference.hpp>
#include <boost/spirit/include/qi_eoi.hpp>
#include <boost/spirit/include/qi_list.hpp>
#include <boost/spirit/include/qi_parse.hpp>
#include <boost/spirit/include/qi_plus.hpp>
#include <boost/spirit/include/qi_sequence.hpp>
#include <boost/spirit/include/qi_string.hpp>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <openssl/evp.h>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "string_tools.h"
#include "crypto/crypto.h"

namespace {
namespace http = epee::net_utils::http;
using fields = std::unordered_map<std::string, std::string>;
using auth_responses = std::vector<fields>;

class test_http_endpoint final : public epee::net_utils::i_service_endpoint
{
public:
  bool do_send(epee::byte_slice message) override
  {
    sent.append(reinterpret_cast<const char*>(message.data()), message.size());
    return true;
  }
  bool close(const bool) override { return true; }
  bool send_done() override { return true; }
  bool call_run_once_service_io() override { return true; }
  bool request_callback() override { return true; }
  boost::asio::io_context& get_io_context() override { return io_context; }
  bool add_ref() override { return true; }
  bool release() override { return true; }

  boost::asio::io_context io_context;
  std::string sent;
};

class dummy_client
{
public:
  bool connect(const std::string&, int, std::chrono::milliseconds, bool = false, const std::string& = "0.0.0.0") { return true; }
  bool connect(const std::string&, const std::string&, std::chrono::milliseconds, bool = false, const std::string& = "0.0.0.0") { return true; }
  bool disconnect() { return true; }
  bool shutdown() { return true; }
  bool send(const boost::string_ref, std::chrono::milliseconds) { return true; }
  bool send(const void*, size_t) { return true; }
  bool recv(std::string& buff, std::chrono::milliseconds)
  {
    buff = data;
    data.clear();
    return true;
  }
  void set_ssl(epee::net_utils::ssl_options_t) { }
  bool is_connected(bool *ssl = NULL) { return true; }
  uint64_t get_bytes_sent() const { return 1; }
  uint64_t get_bytes_received() const { return 1; }

  void set_test_data(const std::string& s) { data = s; }

private:
  std::string data;
};

class test_http_client final : public http::http_simple_client_template<dummy_client>
{
public:
  bool on_header(const http::http_response_info& headers) override
  {
    ++headers_seen;
    last_headers = headers;
    return true;
  }

  http::http_response_info last_headers;
  unsigned headers_seen = 0;
};

class capturing_http_handler final : public http::i_http_server_handler<epee::net_utils::connection_context_base>
{
public:
  bool handle_http_request(
    const http::http_request_info& query_info,
    http::http_response_info& response,
    epee::net_utils::connection_context_base&) override
  {
    requests.push_back(query_info);
    response.m_response_code = 200;
    response.m_response_comment = "OK";
    response.m_mime_tipe = "text/plain";
    return true;
  }

  std::vector<http::http_request_info> requests;
};

struct http_request_capture
{
  std::vector<bool> results;
  std::vector<http::http_request_info> requests;
  std::string sent;
};

http_request_capture feed_http_request(const std::vector<std::string>& chunks, size_t max_content_length = std::numeric_limits<size_t>::max(), std::vector<std::string> access_control_origins = {})
{
  capturing_http_handler handler;
  test_http_endpoint endpoint;
  epee::net_utils::connection_context_base context;
  http::custum_handler_config<epee::net_utils::connection_context_base> config;
  config.m_phandler = &handler;
  config.m_max_content_length = max_content_length;
  std::sort(access_control_origins.begin(), access_control_origins.end());
  config.m_access_control_origins = std::move(access_control_origins);

  http::http_custom_handler<epee::net_utils::connection_context_base> connection(&endpoint, config, context);
  std::vector<bool> results;
  for (const std::string& chunk : chunks)
    results.push_back(connection.handle_recv(chunk.data(), chunk.size()));

  return {results, handler.requests, endpoint.sent};
}

http_request_capture feed_http_request(const std::string& request, size_t max_content_length = std::numeric_limits<size_t>::max())
{
  return feed_http_request(std::vector<std::string>{request}, max_content_length);
}

void rng(size_t len, uint8_t *ptr)
{
  crypto::rand(len, ptr);
}

std::string quoted(std::string str)
{
  str.insert(str.begin(), '"');
  str.push_back('"');
  return str;
}

void write_fields(std::string& out, const fields& args)
{
  namespace karma = boost::spirit::karma;
  karma::generate(
    std::back_inserter(out),
    (karma::string << " = " << karma::string) % " , ", 
    args);
}

std::string write_fields(const fields& args)
{
  std::string out{};
  write_fields(out, args);
  return out;
}

http::http_request_info make_request(const fields& args, const std::string& uri = {})
{
  std::string out{"   DIGEST   "};
  write_fields(out, args);

  http::http_request_info request{};
  request.m_http_method_str = "NOP";
  request.m_URI = uri;
  request.m_header_info.m_etc_fields.push_back(
    std::make_pair(u8"authorization", std::move(out))
  );
  return request;
}

http::http_response_info make_response(const auth_responses& choices)
{
  http::http_response_info response{};
  for (const auto& choice : choices)
  {
    std::string out{"   DIGEST   "};
    write_fields(out, choice);

    response.m_header_info.m_etc_fields.push_back(
      std::make_pair(u8"WWW-authenticate", std::move(out))
    );
  }
  return response;
}

bool has_same_fields(const auth_responses& in)
{
  const std::vector<std::string> check{u8"nonce", u8"qop", u8"realm", u8"stale"};
  
  auto current = in.begin();
  const auto end = in.end();
  if (current == end)
    return true;

  ++current;
  for ( ; current != end; ++current )
  {
    for (const auto& field : check)
    {
      const std::string& expected = in[0].at(field);
      const std::string& actual = current->at(field);
      EXPECT_EQ(expected, actual);
      if (expected != actual)
        return false;
    }
  }
  return true;
}

bool is_unauthorized(const http::http_response_info& response)
{
  EXPECT_EQ(401, response.m_response_code);
  EXPECT_STREQ(u8"Unauthorized", response.m_response_comment.c_str());
  EXPECT_STREQ(u8"text/html", response.m_mime_tipe.c_str());
  return response.m_response_code == 401 &&
    response.m_response_comment == u8"Unauthorized" &&
    response.m_mime_tipe == u8"text/html";
}

fields parse_fields(const std::string& value)
{
  namespace qi = boost::spirit::qi;

  fields out{};
  const bool rc = qi::parse(
    value.begin(), value.end(),
    qi::lit(u8"Digest ") >> ((
        +qi::ascii::alpha >>
        qi::lit('=') >> (
          (qi::lit('"') >> +(qi::ascii::char_ - '"') >> qi::lit('"')) |
          +(qi::ascii::graph - qi::ascii::char_(u8"()<>@,;:\\\"/[]?={}"))
        )
      ) % ','
    ) >> qi::eoi,
    out
  );
  if (!rc)
    throw std::runtime_error{"Bad field given in HTTP header"};

  return out;
}

auth_responses parse_response(const http::http_response_info& response)
{
  auth_responses result{};

  const auto end = response.m_additional_fields.end();
  for (auto current = response.m_additional_fields.begin();; ++current)
  {
    current = std::find_if(current, end, [] (const std::pair<std::string, std::string>& field) {
        return boost::equals(u8"WWW-authenticate", field.first);
    });

    if (current == end)
      return result;

    result.push_back(parse_fields(current->second));
  }
  return result;
}

std::string md5_hex(const std::string& in)
{
  std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), &EVP_MD_CTX_free);
  EVP_DigestInit(ctx.get(), EVP_md5());
  EVP_DigestUpdate(
    ctx.get(),
    reinterpret_cast<const std::uint8_t*>(in.data()),
    in.size()
  );

  std::array<std::uint8_t, 16> digest{{}};
  EVP_DigestFinal(ctx.get(), digest.data(), NULL);
  return epee::string_tools::pod_to_hex(digest);
}

std::string get_a1(const http::login& user, const fields& src)
{
  const std::string& realm = src.at(u8"realm");
  return boost::join(
    std::vector<std::string>{user.username, realm, std::string(user.password.data(), user.password.size())}, u8":"
  );
}

std::string get_a1(const http::login& user, const auth_responses& responses)
{
  return get_a1(user, responses.at(0));
}

std::string get_a1_sess(const http::login& user, const std::string& cnonce, const auth_responses& responses)
{
  const std::string& nonce = responses.at(0).at(u8"nonce");
  return boost::join(
    std::vector<std::string>{md5_hex(get_a1(user, responses)), nonce, cnonce}, u8":"
  );
}

std::string get_a2(const std::string& uri)
{
  return boost::join(std::vector<std::string>{"NOP", uri}, u8":");
}

std::string get_nc(std::uint32_t count)
{
  namespace karma = boost::spirit::karma;
  std::string out;
  karma::generate(
    std::back_inserter(out),
    karma::right_align(8, '0')[karma::uint_generator<std::uint32_t, 16>{}],
    count
  );

  return out;
}
}

TEST(HTTP_Server_Auth, NotRequired)
{
  http::http_server_auth auth{}; // no rng here
  EXPECT_FALSE(auth.get_response(http::http_request_info{}));
}

TEST(HTTP, RpcConnectionLimitKeyIPv6By64)
{
  const epee::net_utils::network_address ipv6_a{
    epee::net_utils::ipv6_network_address{
      boost::asio::ip::make_address_v6("2001:db8:abcd:1234:1111:2222:3333:4444"), 18081
    }
  };
  const epee::net_utils::network_address ipv6_b{
    epee::net_utils::ipv6_network_address{
      boost::asio::ip::make_address_v6("2001:db8:abcd:1234:ffff:eeee:dddd:cccc"), 18081
    }
  };
  const epee::net_utils::network_address ipv6_c{
    epee::net_utils::ipv6_network_address{
      boost::asio::ip::make_address_v6("2001:db8:abcd:1235::1"), 18081
    }
  };

  EXPECT_EQ("2001:db8:abcd:1234::/64", http::get_rpc_connection_limit_key(ipv6_a));
  EXPECT_EQ(http::get_rpc_connection_limit_key(ipv6_a), http::get_rpc_connection_limit_key(ipv6_b));
  EXPECT_NE(http::get_rpc_connection_limit_key(ipv6_a), http::get_rpc_connection_limit_key(ipv6_c));

  const epee::net_utils::network_address loopback{
    epee::net_utils::ipv6_network_address{boost::asio::ip::address_v6::loopback(), 18081}
  };
  EXPECT_EQ(loopback.host_str(), http::get_rpc_connection_limit_key(loopback));

  const epee::net_utils::network_address link_local{
    epee::net_utils::ipv6_network_address{boost::asio::ip::make_address_v6("fe80::1"), 18081}
  };
  EXPECT_EQ(link_local.host_str(), http::get_rpc_connection_limit_key(link_local));

  const epee::net_utils::network_address unique_local_fc{
    epee::net_utils::ipv6_network_address{boost::asio::ip::make_address_v6("fc00::1"), 18081}
  };
  EXPECT_EQ(unique_local_fc.host_str(), http::get_rpc_connection_limit_key(unique_local_fc));

  const epee::net_utils::network_address unique_local_fd{
    epee::net_utils::ipv6_network_address{boost::asio::ip::make_address_v6("fd00::1"), 18081}
  };
  EXPECT_EQ(unique_local_fd.host_str(), http::get_rpc_connection_limit_key(unique_local_fd));

  const epee::net_utils::network_address unspecified{
    epee::net_utils::ipv6_network_address{boost::asio::ip::address_v6::any(), 18081}
  };
  EXPECT_EQ(unspecified.host_str(), http::get_rpc_connection_limit_key(unspecified));

  const epee::net_utils::network_address multicast{
    epee::net_utils::ipv6_network_address{boost::asio::ip::make_address_v6("ff00::1"), 18081}
  };
  EXPECT_EQ(multicast.host_str(), http::get_rpc_connection_limit_key(multicast));

  const epee::net_utils::network_address site_local{
    epee::net_utils::ipv6_network_address{boost::asio::ip::make_address_v6("fec0::1"), 18081}
  };
  EXPECT_EQ(site_local.host_str(), http::get_rpc_connection_limit_key(site_local));

  uint32_t ip = 0;
  ASSERT_TRUE(epee::string_tools::get_ip_int32_from_string(ip, "203.0.113.1"));
  const epee::net_utils::network_address ipv4{
    epee::net_utils::ipv4_network_address{ip, 18081}
  };
  EXPECT_EQ(ipv4.host_str(), http::get_rpc_connection_limit_key(ipv4));

  boost::asio::ip::address_v6::bytes_type bytes = {};
  bytes[10] = 0xff;
  bytes[11] = 0xff;
  bytes[12] = 203;
  bytes[13] = 0;
  bytes[14] = 113;
  bytes[15] = 1;
  const epee::net_utils::network_address mapped{
    epee::net_utils::ipv6_network_address{boost::asio::ip::address_v6{bytes}, 18081}
  };
  EXPECT_EQ(mapped.host_str(), http::get_rpc_connection_limit_key(mapped));
}

TEST(HTTP_Server_Auth, MissingAuth)
{
  http::http_server_auth auth{{"foo", "bar"}, rng};
  EXPECT_TRUE(bool(auth.get_response(http::http_request_info{})));
  {
    http::http_request_info request{};
    request.m_header_info.m_etc_fields.push_back({"\xFF", "\xFF"});
    EXPECT_TRUE(bool(auth.get_response(request)));
  }
}

TEST(HTTP_Server_Auth, BadSyntax)
{
  http::http_server_auth auth{{"foo", "bar"}, rng};
  EXPECT_TRUE(bool(auth.get_response(make_request({{u8"algorithm", "fo\xFF"}}))));
  EXPECT_TRUE(bool(auth.get_response(make_request({{u8"cnonce", "\"000\xFF\""}}))));
  EXPECT_TRUE(bool(auth.get_response(make_request({{u8"cnonce \xFF =", "\"000\xFF\""}}))));
  EXPECT_TRUE(bool(auth.get_response(make_request({{u8" \xFF cnonce", "\"000\xFF\""}}))));
}

TEST(HTTP_Server_Auth, MD5)
{
  http::login user{"foo", "bar"};
  http::http_server_auth auth{user, rng};

  const auto response = auth.get_response(make_request(fields{}));
  ASSERT_TRUE(bool(response));
  EXPECT_TRUE(is_unauthorized(*response));

  const auto fields = parse_response(*response);
  ASSERT_LE(2u, fields.size());
  EXPECT_TRUE(has_same_fields(fields));

  const std::string& nonce = fields[0].at(u8"nonce");
  EXPECT_EQ(24, nonce.size());

  const std::string uri{"/some_foo_thing"};

  const std::string a1 = get_a1(user, fields);
  const std::string a2 = get_a2(uri);

  const std::string auth_code = md5_hex(
    boost::join(std::vector<std::string>{md5_hex(a1), nonce, md5_hex(a2)}, u8":")
  );

  const auto request = make_request({
    {u8"nonce", quoted(nonce)},
    {u8"realm", quoted(fields[0].at(u8"realm"))},
    {u8"response", quoted(auth_code)},
    {u8"uri", quoted(uri)},
    {u8"username", quoted(user.username)}
  }, uri);

  EXPECT_FALSE(bool(auth.get_response(request)));

  const auto response2 = auth.get_response(request);
  ASSERT_TRUE(bool(response2));
  EXPECT_TRUE(is_unauthorized(*response2));

  const auto fields2 = parse_response(*response2);
  ASSERT_LE(2u, fields2.size());
  EXPECT_TRUE(has_same_fields(fields2));

  EXPECT_NE(nonce, fields2[0].at(u8"nonce"));
  EXPECT_STREQ(u8"true", fields2[0].at(u8"stale").c_str());
}

TEST(HTTP_Server_Auth, MD5_sess)
{
  constexpr const char cnonce[] = "not a good cnonce";

  http::login user{"foo", "bar"};
  http::http_server_auth auth{user, rng};

  const auto response = auth.get_response(make_request(fields{}));
  ASSERT_TRUE(bool(response));
  EXPECT_TRUE(is_unauthorized(*response));

  const auto fields = parse_response(*response);
  ASSERT_LE(2u, fields.size());
  EXPECT_TRUE(has_same_fields(fields));

  const std::string& nonce = fields[0].at(u8"nonce");
  EXPECT_EQ(24, nonce.size());

  const std::string uri{"/some_foo_thing"};

  const std::string a1 = get_a1_sess(user, cnonce, fields);
  const std::string a2 = get_a2(uri);

  const std::string auth_code = md5_hex(
    boost::join(std::vector<std::string>{md5_hex(a1), nonce, md5_hex(a2)}, u8":")
  );

  const auto request = make_request({
    {u8"algorithm", u8"md5-sess"},
    {u8"cnonce", quoted(cnonce)},
    {u8"nonce", quoted(nonce)},
    {u8"realm", quoted(fields[0].at(u8"realm"))},
    {u8"response", quoted(auth_code)},
    {u8"uri", quoted(uri)},
    {u8"username", quoted(user.username)}
  }, uri);

  EXPECT_FALSE(bool(auth.get_response(request)));

  const auto response2 = auth.get_response(request);
  ASSERT_TRUE(bool(response2));
  EXPECT_TRUE(is_unauthorized(*response2));

  const auto fields2 = parse_response(*response2);
  ASSERT_LE(2u, fields2.size());
  EXPECT_TRUE(has_same_fields(fields2));

  EXPECT_NE(nonce, fields2[0].at(u8"nonce"));
  EXPECT_STREQ(u8"true", fields2[0].at(u8"stale").c_str());
}

TEST(HTTP_Server_Auth, MD5_auth)
{
  constexpr const char cnonce[] = "not a nonce";
  constexpr const char qop[] = "auth";

  http::login user{"foo", "bar"};
  http::http_server_auth auth{user, rng};

  const auto response = auth.get_response(make_request(fields{}));
  ASSERT_TRUE(bool(response));
  EXPECT_TRUE(is_unauthorized(*response));

  const auto parsed = parse_response(*response);
  ASSERT_LE(2u, parsed.size());
  EXPECT_TRUE(has_same_fields(parsed));

  const std::string& nonce = parsed[0].at(u8"nonce");
  EXPECT_EQ(24, nonce.size());

  const std::string uri{"/some_foo_thing"};

  const std::string a1 = get_a1(user, parsed);
  const std::string a2 = get_a2(uri);
  std::string nc = get_nc(1);

  const auto generate_auth = [&] {
    return md5_hex(
      boost::join(
        std::vector<std::string>{md5_hex(a1), nonce, nc, cnonce, qop, md5_hex(a2)}, u8":"
      )
    );
  };

  fields args{
    {u8"algorithm", quoted(u8"md5")},
    {u8"cnonce", quoted(cnonce)},
    {u8"nc", nc},
    {u8"nonce", quoted(nonce)},
    {u8"qop", quoted(qop)},
    {u8"realm", quoted(parsed[0].at(u8"realm"))},
    {u8"response", quoted(generate_auth())},
    {u8"uri", quoted(uri)},
    {u8"username", quoted(user.username)}
  };

  const auto request = make_request(args, uri);
  EXPECT_FALSE(bool(auth.get_response(request)));

  for (unsigned i = 2; i < 20; ++i)
  {
    nc = get_nc(i);
    args.at(u8"nc") = nc;
    args.at(u8"response") = quoted(generate_auth());
    EXPECT_FALSE(auth.get_response(make_request(args, uri)));
  }

  const auto replay = auth.get_response(request);
  ASSERT_TRUE(bool(replay));
  EXPECT_TRUE(is_unauthorized(*replay));

  const auto parsed_replay = parse_response(*replay);
  ASSERT_LE(2u, parsed_replay.size());
  EXPECT_TRUE(has_same_fields(parsed_replay));

  EXPECT_NE(nonce, parsed_replay[0].at(u8"nonce"));
  EXPECT_STREQ(u8"true", parsed_replay[0].at(u8"stale").c_str());
}

TEST(HTTP_Server_Auth, MD5_sess_auth)
{
  constexpr const char cnonce[] = "not a nonce";
  constexpr const char qop[] = "auth";

  http::login user{"foo", "bar"};
  http::http_server_auth auth{user, rng};

  const auto response = auth.get_response(make_request(fields{}));
  ASSERT_TRUE(bool(response));
  EXPECT_TRUE(is_unauthorized(*response));

  const auto parsed = parse_response(*response);
  ASSERT_LE(2u, parsed.size());
  EXPECT_TRUE(has_same_fields(parsed));

  const std::string& nonce = parsed[0].at(u8"nonce");
  EXPECT_EQ(24, nonce.size());

  const std::string uri{"/some_foo_thing"};

  const std::string a1 = get_a1_sess(user, cnonce, parsed);
  const std::string a2 = get_a2(uri);
  std::string nc = get_nc(1);

  const auto generate_auth = [&] {
    return md5_hex(
      boost::join(
        std::vector<std::string>{md5_hex(a1), nonce, nc, cnonce, qop, md5_hex(a2)}, u8":"
      )
    );
  };

  fields args{
    {u8"algorithm", u8"md5-sess"},
    {u8"cnonce", quoted(cnonce)},
    {u8"nc", nc},
    {u8"nonce", quoted(nonce)},
    {u8"qop", qop},
    {u8"realm", quoted(parsed[0].at(u8"realm"))},
    {u8"response", quoted(generate_auth())},
    {u8"uri", quoted(uri)},
    {u8"username", quoted(user.username)}
  };

  const auto request = make_request(args, uri);
  EXPECT_FALSE(bool(auth.get_response(request)));

  for (unsigned i = 2; i < 20; ++i)
  {
    nc = get_nc(i);
    args.at(u8"nc") = nc;
    args.at(u8"response") = quoted(generate_auth());
    EXPECT_FALSE(auth.get_response(make_request(args, uri)));
  }

  const auto replay = auth.get_response(request);
  ASSERT_TRUE(bool(replay));
  EXPECT_TRUE(is_unauthorized(*replay));

  const auto parsed_replay = parse_response(*replay);
  ASSERT_LE(2u, parsed_replay.size());
  EXPECT_TRUE(has_same_fields(parsed_replay));

  EXPECT_NE(nonce, parsed_replay[0].at(u8"nonce"));
  EXPECT_STREQ(u8"true", parsed_replay[0].at(u8"stale").c_str());
}

// Regression tests for the post-1.1.2 digest hardening (URI binding, exact algorithm names,
// fixed-length response comparison). Each case asks for a fresh challenge first, because every
// rejected attempt rotates the server nonce.
namespace
{
auth_responses get_challenge(http::http_server_auth& auth)
{
  const auto response = auth.get_response(make_request(fields{}));
  EXPECT_TRUE(bool(response));
  if (!response)
    return {};
  EXPECT_TRUE(is_unauthorized(*response));
  return parse_response(*response);
}

fields make_md5_fields(const http::login& user, const auth_responses& challenge, const std::string& uri)
{
  const std::string& nonce = challenge.at(0).at(u8"nonce");
  const std::string auth_code = md5_hex(
    boost::join(std::vector<std::string>{md5_hex(get_a1(user, challenge)), nonce, md5_hex(get_a2(uri))}, u8":")
  );
  return {
    {u8"nonce", quoted(nonce)},
    {u8"realm", quoted(challenge.at(0).at(u8"realm"))},
    {u8"response", quoted(auth_code)},
    {u8"uri", quoted(uri)},
    {u8"username", quoted(user.username)}
  };
}

//! \return The 401 challenge, or none if the server accepted the request
boost::optional<auth_responses> attempt(http::http_server_auth& auth, const fields& args, const std::string& target)
{
  const auto response = auth.get_response(make_request(args, target));
  if (!response)
    return boost::none;
  EXPECT_TRUE(is_unauthorized(*response));
  return parse_response(*response);
}
} // anonymous namespace

TEST(HTTP_Server_Auth, RejectsUriMismatch)
{
  const http::login user{"foo", "bar"};
  http::http_server_auth auth{user, rng};
  const std::string uri{"/json_rpc"};

  for (const std::string target : {"/stop_daemon", "/json_rpc?x", "/JSON_RPC", "/json_rpc/", ""})
  {
    SCOPED_TRACE(target);
    const auto rejected = attempt(auth, make_md5_fields(user, get_challenge(auth), uri), target);
    ASSERT_TRUE(bool(rejected));
    ASSERT_LE(1u, rejected->size());
    EXPECT_STREQ(u8"false", rejected->at(0).at(u8"stale").c_str());
  }

  // a digest without a uri field cannot authenticate any request
  {
    fields args = make_md5_fields(user, get_challenge(auth), uri);
    args.erase(u8"uri");
    EXPECT_TRUE(bool(attempt(auth, args, uri)));
  }

  // control: the same digest is accepted for the request it was made for
  EXPECT_FALSE(bool(attempt(auth, make_md5_fields(user, get_challenge(auth), uri), uri)));
}

TEST(HTTP_Server_Auth, RejectsUnknownAlgorithm)
{
  const http::login user{"foo", "bar"};
  http::http_server_auth auth{user, rng};
  const std::string uri{"/json_rpc"};

  for (const std::string algorithm : {"MD5X", "MD5-sessX", "MD5-sess-sess", "MD5-", "MD", "SHA-256", "MD5sess"})
  {
    SCOPED_TRACE(algorithm);
    fields args = make_md5_fields(user, get_challenge(auth), uri);
    args.emplace(u8"algorithm", algorithm);
    EXPECT_TRUE(bool(attempt(auth, args, uri)));
  }

  // control: the exact name is accepted, case-insensitively as before
  for (const std::string algorithm : {"MD5", "md5", "\"MD5\""})
  {
    SCOPED_TRACE(algorithm);
    fields args = make_md5_fields(user, get_challenge(auth), uri);
    args.emplace(u8"algorithm", algorithm);
    EXPECT_FALSE(bool(attempt(auth, args, uri)));
  }
}

TEST(HTTP_Server_Auth, RejectsMalformedResponse)
{
  const http::login user{"foo", "bar"};
  http::http_server_auth auth{user, rng};
  const std::string uri{"/json_rpc"};

  const auto with_response = [&] (const std::function<std::string(std::string)>& mutate)
  {
    fields args = make_md5_fields(user, get_challenge(auth), uri);
    std::string& response = args.at(u8"response");
    response = quoted(mutate(response.substr(1, response.size() - 2)));
    return attempt(auth, args, uri);
  };

  EXPECT_TRUE(bool(with_response([] (std::string code) { code.pop_back(); return code; })));
  EXPECT_TRUE(bool(with_response([] (std::string code) { return code + "0"; })));
  EXPECT_TRUE(bool(with_response([] (std::string code) { return code + code; })));
  EXPECT_TRUE(bool(with_response([] (std::string code) { code.back() = (code.back() == '0' ? '1' : '0'); return code; })));
  EXPECT_TRUE(bool(with_response([] (std::string code) { code.front() = (code.front() == '0' ? '1' : '0'); return code; })));
  EXPECT_TRUE(bool(with_response([] (std::string code) { return std::string(code.size(), '0'); })));
  EXPECT_TRUE(bool(with_response([] (std::string) { return std::string{"x"}; })));

  // control: hex case does not matter, as before
  EXPECT_FALSE(bool(with_response([] (std::string code) { boost::to_upper(code); return code; })));
}

TEST(HTTP_Server_Auth, RejectsWrongCredentials)
{
  const http::login user{"foo", "bar"};
  http::http_server_auth auth{user, rng};
  const std::string uri{"/json_rpc"};

  EXPECT_TRUE(bool(attempt(auth, make_md5_fields(http::login{"foo", "baz"}, get_challenge(auth), uri), uri)));
  EXPECT_TRUE(bool(attempt(auth, make_md5_fields(http::login{"Foo", "bar"}, get_challenge(auth), uri), uri)));
  EXPECT_TRUE(bool(attempt(auth, make_md5_fields(http::login{"foo", ""}, get_challenge(auth), uri), uri)));

  // a digest computed for an old nonce is stale after any rejected attempt rotated it
  const fields old = make_md5_fields(user, get_challenge(auth), uri);
  EXPECT_TRUE(bool(attempt(auth, make_md5_fields(http::login{"foo", "baz"}, get_challenge(auth), uri), uri)));
  EXPECT_TRUE(bool(attempt(auth, old, uri)));

  EXPECT_FALSE(bool(attempt(auth, make_md5_fields(user, get_challenge(auth), uri), uri)));
}


TEST(HTTP_Auth, DogFood)
{
  const auto add_auth_field = [] (http::http_request_info& request, http::http_client_auth& client)
  {
    auto field = client.get_auth_field(request.m_http_method_str, request.m_URI);
    EXPECT_TRUE(bool(field));
    if (!field)
      return false;
    request.m_header_info.m_etc_fields.push_back(std::move(*field));
    return true;
  };

  const http::login user{"some_user", "ultimate password"};

  http::http_server_auth server{user, rng};
  http::http_client_auth client{user};

  http::http_request_info request{};
  request.m_http_method_str = "GET";
  request.m_URI = "/FOO";

  auto response = server.get_response(request);
  ASSERT_TRUE(bool(response));
  EXPECT_TRUE(is_unauthorized(*response));
  EXPECT_TRUE(response->m_header_info.m_etc_fields.empty());
  response->m_header_info.m_etc_fields = response->m_additional_fields;

  EXPECT_EQ(http::http_client_auth::kSuccess, client.handle_401(*response));
  EXPECT_TRUE(add_auth_field(request, client));
  EXPECT_FALSE(bool(server.get_response(request)));

  for (unsigned i = 0; i < 1000; ++i)
  {
    request.m_http_method_str += std::to_string(i);
    request.m_header_info.m_etc_fields.clear();
    EXPECT_TRUE(add_auth_field(request, client));
    EXPECT_FALSE(bool(server.get_response(request)));
  }

  // resetting counter should be rejected by server
  request.m_header_info.m_etc_fields.clear();
  client = http::http_client_auth{user};
  EXPECT_EQ(http::http_client_auth::kSuccess, client.handle_401(*response));
  EXPECT_TRUE(add_auth_field(request, client));

  auto response2 = server.get_response(request);
  ASSERT_TRUE(bool(response2));
  EXPECT_TRUE(is_unauthorized(*response2));
  EXPECT_TRUE(response2->m_header_info.m_etc_fields.empty());
  response2->m_header_info.m_etc_fields = response2->m_additional_fields;

  const auth_responses parsed1 = parse_response(*response);
  const auth_responses parsed2 = parse_response(*response2);
  ASSERT_LE(1u, parsed1.size());
  ASSERT_LE(1u, parsed2.size());
  EXPECT_NE(parsed1[0].at(u8"nonce"), parsed2[0].at(u8"nonce"));

  // with stale=true client should reset
  request.m_header_info.m_etc_fields.clear();
  EXPECT_EQ(http::http_client_auth::kSuccess, client.handle_401(*response2));
  EXPECT_TRUE(add_auth_field(request, client));
  EXPECT_FALSE(bool(server.get_response(request)));

  // client should give up if stale=false
  EXPECT_EQ(http::http_client_auth::kBadPassword, client.handle_401(*response));
}

TEST(HTTP_Client_Auth, Unavailable)
{
  http::http_client_auth auth{};
  EXPECT_EQ(http::http_client_auth::kBadPassword, auth.handle_401(http::http_response_info{}));
  EXPECT_FALSE(bool(auth.get_auth_field("GET", "/file")));
}

TEST(HTTP_Client_Auth, MissingAuthenticate)
{
  http::http_client_auth auth{{"foo", "bar"}};
  EXPECT_EQ(http::http_client_auth::kParseFailure, auth.handle_401(http::http_response_info{}));
  EXPECT_FALSE(bool(auth.get_auth_field("POST", "/\xFFname")));
  {
    http::http_response_info response{};
    response.m_additional_fields.push_back({"\xFF", "\xFF"});
    EXPECT_EQ(http::http_client_auth::kParseFailure, auth.handle_401(response));
  }
  EXPECT_FALSE(bool(auth.get_auth_field("DELETE", "/file/does/not/exist")));
}

TEST(HTTP_Client_Auth, BadSyntax)
{
  http::http_client_auth auth{{"foo", "bar"}};
  EXPECT_EQ(http::http_client_auth::kParseFailure, auth.handle_401(make_response({{{u8"realm", "fo\xFF"}}})));
  EXPECT_EQ(http::http_client_auth::kParseFailure, auth.handle_401(make_response({{{u8"domain", "fo\xFF"}}})));
  EXPECT_EQ(http::http_client_auth::kParseFailure, auth.handle_401(make_response({{{u8"nonce", "fo\xFF"}}})));
  EXPECT_EQ(http::http_client_auth::kParseFailure, auth.handle_401(make_response({{{u8"nonce \xFF =", "fo\xFF"}}})));
  EXPECT_EQ(http::http_client_auth::kParseFailure, auth.handle_401(make_response({{{u8" \xFF nonce", "fo\xFF"}}})));
}

TEST(HTTP_Client_Auth, MD5)
{
  constexpr char nonce[] = "some crazy nonce";
  constexpr char realm[] = "the only realm";

  const http::login user{"foo", "bar"};
  http::http_client_auth auth{user};

  auto response = make_response({
    {
      {u8"domain", quoted("ignored")},
      {u8"nonce", quoted(nonce)},
      {u8"REALM", quoted(realm)}
    },
    {
      {u8"algorithm", "null"},
      {u8"domain", quoted("ignored")},
      {u8"nonce", quoted(std::string{"e"} + nonce)},
      {u8"realm", quoted(std::string{"e"} + realm)}
    },
  });

  EXPECT_EQ(http::http_client_auth::kParseFailure, auth.handle_401(response));
}

TEST(HTTP_Client_Auth, MD5_auth)
{
  constexpr char method[] = "NOP";
  constexpr char nonce[] = "some crazy nonce";
  constexpr char opaque[] = "this is the opaque";
  constexpr char qop[] = u8"ignore,auth,ignore";
  constexpr char realm[] = "the only realm";
  constexpr char uri[] = "/some_file";

  const http::login user{"foo", "bar"};
  http::http_client_auth auth{user};

  auto response = make_response({
    {
      {u8"algorithm", u8"MD5"},
      {u8"domain", quoted("ignored")},
      {u8"nonce", quoted(std::string{"e"} + nonce)},
      {u8"realm", quoted(std::string{"e"} + realm)},
      {u8"qop", quoted("some,thing,to,ignore")}
    },
    {
      {u8"algorIthm", quoted(u8"md5")},
      {u8"domain", quoted("ignored")},
      {u8"noNce", quoted(nonce)},
      {u8"opaque", quoted(opaque)},
      {u8"realm", quoted(realm)},
      {u8"QoP", quoted(qop)}
    }
  });

  EXPECT_EQ(http::http_client_auth::kSuccess, auth.handle_401(response));

  for (unsigned i = 1; i < 1000; ++i)
  {
    const std::string nc = get_nc(i);

    const auto auth_field = auth.get_auth_field(method, uri);
    ASSERT_TRUE(bool(auth_field));

    const auto parsed = parse_fields(auth_field->second);
    EXPECT_STREQ(u8"Authorization", auth_field->first.c_str());
    EXPECT_STREQ(u8"MD5", parsed.at(u8"algorithm").c_str());
    EXPECT_STREQ(nonce, parsed.at(u8"nonce").c_str());
    EXPECT_STREQ(opaque, parsed.at(u8"opaque").c_str());
    EXPECT_STREQ(u8"auth", parsed.at(u8"qop").c_str());
    EXPECT_STREQ(uri, parsed.at(u8"uri").c_str());
    EXPECT_EQ(user.username, parsed.at(u8"username"));
    EXPECT_STREQ(realm, parsed.at(u8"realm").c_str());
    EXPECT_EQ(nc, parsed.at(u8"nc"));

    const std::string a1 = get_a1(user, parsed);
    const std::string a2 = get_a2(uri);
    const std::string auth_code = md5_hex(
      boost::join(std::vector<std::string>{md5_hex(a1), nonce, nc, parsed.at(u8"cnonce"), u8"auth", md5_hex(a2)}, u8":")
    );
    EXPECT_TRUE(boost::iequals(auth_code, parsed.at(u8"response")));
  }

  EXPECT_EQ(http::http_client_auth::kBadPassword, auth.handle_401(response));
  response.m_header_info.m_etc_fields.back().second.append(u8"," + write_fields({{u8"stale", u8"trUe"}}));
  EXPECT_EQ(http::http_client_auth::kSuccess, auth.handle_401(response));
}


TEST(HTTP, Parse_Header_Line)
{
  boost::string_view name;
  boost::string_view value;

  ASSERT_TRUE(http::detail::parse_header_line("Host: example.com\r", name, value));
  EXPECT_EQ("Host", name);
  EXPECT_EQ("example.com", value);

  ASSERT_TRUE(http::detail::parse_header_line("Content-Type:\t application/json \t", name, value));
  EXPECT_EQ("Content-Type", name);
  EXPECT_EQ("application/json", value);

  ASSERT_TRUE(http::detail::parse_header_line("Host:example.com", name, value));
  EXPECT_EQ("Host", name);
  EXPECT_EQ("example.com", value);

  ASSERT_TRUE(http::detail::parse_header_line("X!#$%&'*+-.^_`|~: value", name, value));
  EXPECT_EQ("X!#$%&'*+-.^_`|~", name);
  EXPECT_EQ("value", value);

  EXPECT_FALSE(http::detail::parse_header_line("", name, value));
  EXPECT_FALSE(http::detail::parse_header_line("Host : example.com", name, value));
  EXPECT_FALSE(http::detail::parse_header_line(" Content-Length: 1", name, value));
  EXPECT_FALSE(http::detail::parse_header_line("\tContent-Length: 1", name, value));
  EXPECT_FALSE(http::detail::parse_header_line("Bad Header", name, value));
  EXPECT_FALSE(http::detail::parse_header_line("Host example.com", name, value));
  EXPECT_FALSE(http::detail::parse_header_line("GET / HTTP/1.1", name, value));
}

TEST(HTTP, Server_Parses_Content_Length_First_Header)
{
  const std::string body = "0123456789";
  const auto capture = feed_http_request(
    "POST /json_rpc HTTP/1.1\r\n"
    "Content-Length: 10\r\n"
    "Host: example.com\r\n"
    "\r\n" + body
  );

  ASSERT_EQ(1u, capture.results.size());
  ASSERT_TRUE(capture.results.front());
  ASSERT_EQ(1u, capture.requests.size());
  EXPECT_STREQ("10", capture.requests.front().m_header_info.m_content_length.c_str());
  EXPECT_EQ(body, capture.requests.front().m_body);
}

TEST(HTTP, Server_Parses_First_Header_After_Split_Request_Line)
{
  const std::string body = "0123456789";
  const auto capture = feed_http_request({
    "POST /json_rpc HTTP/1.1\r\n",
    "Content-Length: 10\r\n"
    "Host: example.com\r\n"
    "\r\n" + body
  });

  ASSERT_EQ(2u, capture.results.size());
  EXPECT_TRUE(capture.results[0]);
  EXPECT_TRUE(capture.results[1]);
  ASSERT_EQ(1u, capture.requests.size());
  EXPECT_STREQ("10", capture.requests.front().m_header_info.m_content_length.c_str());
  EXPECT_EQ(body, capture.requests.front().m_body);
}

TEST(HTTP, Server_Rejects_Malformed_First_Header)
{
  const auto capture = feed_http_request(
    "GET / HTTP/1.1\r\n"
    "Bad Header Without Colon\r\n"
    "Host: example.com\r\n"
    "\r\n"
  );

  ASSERT_EQ(1u, capture.results.size());
  EXPECT_FALSE(capture.results.front());
  EXPECT_TRUE(capture.requests.empty());
}

TEST(HTTP, Server_Rejects_Malformed_Later_Header)
{
  const auto capture = feed_http_request(
    "GET / HTTP/1.1\r\n"
    "Host: example.com\r\n"
    "Bad Header Without Colon\r\n"
    "\r\n"
  );

  ASSERT_EQ(1u, capture.results.size());
  EXPECT_FALSE(capture.results.front());
  EXPECT_TRUE(capture.requests.empty());
}

TEST(HTTP, Server_Keeps_Unknown_First_Header)
{
  const auto capture = feed_http_request(
    "GET / HTTP/1.1\r\n"
    "X-Test: abc\r\n"
    "Host: example.com\r\n"
    "\r\n"
  );

  ASSERT_EQ(1u, capture.results.size());
  ASSERT_TRUE(capture.results.front());
  ASSERT_EQ(1u, capture.requests.size());
  ASSERT_EQ(1u, capture.requests.front().m_header_info.m_etc_fields.size());
  EXPECT_STREQ("X-Test", capture.requests.front().m_header_info.m_etc_fields.front().first.c_str());
  EXPECT_STREQ("abc", capture.requests.front().m_header_info.m_etc_fields.front().second.c_str());
}

TEST(HTTP, Server_Accepts_Request_Within_Size_Limit)
{
  const std::string head =
    "POST /json_rpc HTTP/1.1\r\n"
    "Content-Length: 10\r\n"
    "\r\n";
  const auto capture = feed_http_request(head + "0123456789", head.size() + 10);

  ASSERT_EQ(1u, capture.results.size());
  EXPECT_TRUE(capture.results.front());
  ASSERT_EQ(1u, capture.requests.size());
  EXPECT_EQ("0123456789", capture.requests.front().m_body);
}

TEST(HTTP, Server_Rejects_Declared_Oversized_Body_Before_Reading_It)
{
  // only the header is sent: the request must be refused on the declared length alone
  const auto capture = feed_http_request(
    "POST /json_rpc HTTP/1.1\r\n"
    "Content-Length: 1000000000\r\n"
    "\r\n",
    1024
  );

  ASSERT_EQ(1u, capture.results.size());
  EXPECT_FALSE(capture.results.front());
  EXPECT_TRUE(capture.requests.empty());
}

TEST(HTTP, Server_Rejects_Header_Plus_Body_Over_Size_Limit)
{
  const std::string head =
    "POST /json_rpc HTTP/1.1\r\n"
    "Content-Length: 10\r\n"
    "\r\n";
  const auto capture = feed_http_request({head}, head.size() + 9);

  ASSERT_EQ(1u, capture.results.size());
  EXPECT_FALSE(capture.results.front());
  EXPECT_TRUE(capture.requests.empty());
}

TEST(HTTP, Server_Rejects_Streamed_Data_Over_Size_Limit)
{
  // no Content-Length: the bytes read so far still count against the limit
  const auto capture = feed_http_request({
    "POST /json_rpc HTTP/1.1\r\n",
    "X-Filler: " + std::string(2000, 'a') + "\r\n"
  }, 1024);

  ASSERT_EQ(2u, capture.results.size());
  EXPECT_TRUE(capture.results[0]);
  EXPECT_FALSE(capture.results[1]);
  EXPECT_TRUE(capture.requests.empty());
}

TEST(HTTP, Server_Rejects_Duplicate_Content_Length)
{
  for (const char* second : {"10", "5"})
  {
    const auto capture = feed_http_request(
      std::string("POST /json_rpc HTTP/1.1\r\n"
      "Content-Length: 10\r\n"
      "Content-Length: ") + second + "\r\n"
      "\r\n"
      "0123456789"
    );

    ASSERT_EQ(1u, capture.results.size());
    EXPECT_FALSE(capture.results.front()) << second;
    EXPECT_TRUE(capture.requests.empty()) << second;
  }
}

TEST(HTTP, Server_Rejects_Transfer_Encoding)
{
  for (const char* te : {"chunked", "identity", "gzip, chunked", ""})
  {
    const auto capture = feed_http_request(
      std::string("POST /json_rpc HTTP/1.1\r\n"
      "Transfer-Encoding: ") + te + "\r\n"
      "\r\n"
      "a\r\n0123456789\r\n0\r\n\r\n"
    );

    ASSERT_EQ(1u, capture.results.size());
    EXPECT_FALSE(capture.results.front()) << te;
    EXPECT_TRUE(capture.requests.empty()) << te;
  }

  const auto both = feed_http_request(
    "POST /json_rpc HTTP/1.1\r\n"
    "Content-Length: 10\r\n"
    "Transfer-Encoding: chunked\r\n"
    "\r\n"
    "0123456789"
  );
  ASSERT_EQ(1u, both.results.size());
  EXPECT_FALSE(both.results.front());
  EXPECT_TRUE(both.requests.empty());
}

TEST(HTTP, Server_Rejects_Malformed_Content_Length)
{
  for (const char* len : {"", "10abc", "abc10", "+10", "-1", "1 0", "10, 10", "0x10", "99999999999999999999999999"})
  {
    const auto capture = feed_http_request(
      std::string("POST /json_rpc HTTP/1.1\r\n"
      "Content-Length: ") + len + "\r\n"
      "\r\n"
      "0123456789"
    );

    ASSERT_EQ(1u, capture.results.size());
    EXPECT_FALSE(capture.results.front()) << len;
    EXPECT_TRUE(capture.requests.empty()) << len;
  }
}

TEST(HTTP, Server_Accepts_Content_Length_With_Blanks_And_Zeros)
{
  const auto capture = feed_http_request(
    "POST /json_rpc HTTP/1.1\r\n"
    "Content-Length: \t 0010 \t\r\n"
    "\r\n"
    "0123456789"
  );

  ASSERT_EQ(1u, capture.results.size());
  EXPECT_TRUE(capture.results.front());
  ASSERT_EQ(1u, capture.requests.size());
  EXPECT_EQ("0123456789", capture.requests.front().m_body);
}

namespace
{
  http_request_capture feed_browser_request(const std::string& headers, std::vector<std::string> origins = {})
  {
    return feed_http_request({
      "POST /json_rpc HTTP/1.1\r\n"
      "Host: 127.0.0.1:39081\r\n" + headers +
      "Content-Length: 2\r\n"
      "\r\n"
      "{}"
    }, std::numeric_limits<size_t>::max(), std::move(origins));
  }

  bool refused(const http_request_capture& capture)
  {
    return capture.requests.empty() && capture.sent.rfind("HTTP/1.1 403 Forbidden\r\n", 0) == 0;
  }
}

TEST(HTTP, Server_Serves_Clients_Without_Browser_Headers)
{
  const auto capture = feed_browser_request("User-Agent: curl/8.5.0\r\n");
  ASSERT_EQ(1u, capture.requests.size());
  EXPECT_EQ(0u, capture.sent.rfind("HTTP/1.1 200 OK\r\n", 0));
}

TEST(HTTP, Server_Refuses_Web_Page_With_Foreign_Origin)
{
  // a form POST or fetch() from a web page to a node or wallet on localhost
  EXPECT_TRUE(refused(feed_browser_request("Origin: https://evil.example\r\nContent-Type: text/plain\r\n")));
  EXPECT_TRUE(refused(feed_browser_request("Origin: null\r\n")));
  EXPECT_TRUE(refused(feed_browser_request("Origin: https://evil.example\r\n", {"https://wallet.example"})));
}

TEST(HTTP, Server_Refuses_Browser_Request_Without_Origin)
{
  // an <img src="http://127.0.0.1:39081/stop_daemon"> sends no Origin, but fetch metadata
  const auto img = feed_http_request(
    "GET /stop_daemon HTTP/1.1\r\n"
    "Host: 127.0.0.1:39081\r\n"
    "sec-fetch-site: cross-site\r\n"
    "sec-fetch-mode: no-cors\r\n"
    "sec-fetch-dest: image\r\n"
    "\r\n"
  );
  EXPECT_TRUE(refused(img));
  // a DNS-rebinding page looks same-origin to the browser
  EXPECT_TRUE(refused(feed_browser_request("Sec-Fetch-Site: same-origin\r\nSec-Fetch-Mode: cors\r\n")));
  EXPECT_TRUE(refused(feed_browser_request("Sec-Fetch-Dest: empty\r\n")));
}

TEST(HTTP, Server_Serves_Allowed_Origin_And_Direct_Navigation)
{
  const auto allowed = feed_browser_request("Origin: https://wallet.example\r\nSec-Fetch-Site: cross-site\r\n", {"https://wallet.example"});
  ASSERT_EQ(1u, allowed.requests.size());
  EXPECT_NE(std::string::npos, allowed.sent.find("Access-Control-Allow-Origin: https://wallet.example\r\n"));

  EXPECT_EQ(1u, feed_browser_request("Origin: https://any.example\r\n", {"*"}).requests.size());

  // the user typed the URL into the address bar or opened a bookmark
  const auto typed = feed_http_request(
    "GET /get_info HTTP/1.1\r\n"
    "Host: 127.0.0.1:39081\r\n"
    "Sec-Fetch-Site: none\r\n"
    "Sec-Fetch-Mode: navigate\r\n"
    "Sec-Fetch-User: ?1\r\n"
    "Sec-Fetch-Dest: document\r\n"
    "\r\n"
  );
  EXPECT_EQ(1u, typed.requests.size());
}

// Post-1.1.2 hardening: refused requests (web page, failed digest authentication) are answered without
// holding their body in memory, and an accepted request is authenticated exactly once.
namespace
{
  using test_connection = http::http_custom_handler<epee::net_utils::connection_context_base>;

  struct fed_connection
  {
    explicit fed_connection(boost::optional<http::login> user)
    {
      config.m_phandler = &handler;
      config.m_user = std::move(user);
      config.rng = rng;
      connection.reset(new test_connection{&endpoint, config, context});
    }

    bool feed(const std::string& data) { return connection->handle_recv(data.data(), data.size()); }
    std::string take_sent() { std::string out; out.swap(endpoint.sent); return out; }

    capturing_http_handler handler;
    test_http_endpoint endpoint;
    epee::net_utils::connection_context_base context;
    http::custum_handler_config<epee::net_utils::connection_context_base> config;
    std::unique_ptr<test_connection> connection;
  };

  std::string header_value(const std::string& response, const std::string& name)
  {
    const std::string key = name + "=\"";
    const std::size_t start = response.find(key);
    if (start == std::string::npos)
      return {};
    const std::size_t end = response.find('"', start + key.size());
    return end == std::string::npos ? std::string{} : response.substr(start + key.size(), end - start - key.size());
  }

  //! RFC 2069 digest for `method` `uri`, answering the challenge in the raw 401 `response`
  std::string digest_header(const http::login& user, const std::string& response, const std::string& method, const std::string& uri)
  {
    const std::string nonce = header_value(response, "nonce");
    const std::string realm = header_value(response, "realm");
    EXPECT_FALSE(nonce.empty());
    const std::string a1 = user.username + ":" + realm + ":" + std::string(user.password.data(), user.password.size());
    const std::string code = md5_hex(md5_hex(a1) + ":" + nonce + ":" + md5_hex(method + ":" + uri));
    return "Authorization: Digest username=\"" + user.username + "\", realm=\"" + realm + "\", nonce=\"" + nonce +
      "\", uri=\"" + uri + "\", response=\"" + code + "\"\r\n";
  }

  const std::string json_rpc_head = "POST /json_rpc HTTP/1.1\r\nHost: 127.0.0.1:39082\r\n";
}

TEST(HTTP, Server_Skips_Body_Of_Unauthenticated_Request)
{
  const http::login user{"foo", "bar"};
  fed_connection c{user};

  // 1 MB body without credentials: refused at the header, the body is read but not stored
  EXPECT_TRUE(c.feed(json_rpc_head + "Content-Length: 1000000\r\n\r\n"));
  for (unsigned i = 0; i < 9; ++i)
  {
    EXPECT_TRUE(c.feed(std::string(100000, 'x')));
    EXPECT_EQ(0u, c.connection->get_buffered_body_size());
  }
  EXPECT_TRUE(c.endpoint.sent.empty()); // answered once the whole request is read
  EXPECT_TRUE(c.feed(std::string(100000, 'x')));
  const std::string challenge = c.take_sent();
  EXPECT_EQ(0u, challenge.rfind("HTTP/1.1 401 Unauthorized\r\n", 0));
  EXPECT_NE(std::string::npos, challenge.find("WWW-authenticate: Digest"));
  EXPECT_TRUE(c.handler.requests.empty());

  // same keep-alive connection: the next request is framed correctly and is authenticated exactly once
  // (RFC 2069 digests are valid for one attempt only, so a second count would refuse it as stale)
  EXPECT_TRUE(c.feed(json_rpc_head + digest_header(user, challenge, "POST", "/json_rpc") + "Content-Length: 2\r\n\r\n{"));
  EXPECT_EQ(1u, c.connection->get_buffered_body_size());
  EXPECT_TRUE(c.feed("}"));
  ASSERT_EQ(1u, c.handler.requests.size());
  EXPECT_EQ("{}", c.handler.requests.front().m_body);
  EXPECT_EQ(0u, c.take_sent().rfind("HTTP/1.1 200 OK\r\n", 0));
}

TEST(HTTP, Server_Skips_Body_Of_Request_With_Wrong_Credentials)
{
  const http::login user{"foo", "bar"};
  fed_connection c{user};

  EXPECT_TRUE(c.feed(json_rpc_head + "Content-Length: 0\r\n\r\n"));
  std::string challenge = c.take_sent();
  EXPECT_EQ(0u, challenge.rfind("HTTP/1.1 401 Unauthorized\r\n", 0));

  // wrong password, a digest made for another URI, then a digest for another method
  const std::vector<std::pair<http::login, std::pair<std::string, std::string>>> attempts{
    {http::login{"foo", "baz"}, {"POST", "/json_rpc"}},
    {user, {"POST", "/get_info"}},
    {user, {"GET", "/json_rpc"}}
  };
  for (const auto& attempt : attempts)
  {
    const std::string auth = digest_header(attempt.first, challenge, attempt.second.first, attempt.second.second);
    EXPECT_TRUE(c.feed(json_rpc_head + auth + "Content-Length: 7\r\n\r\n{\"a\""));
    EXPECT_EQ(0u, c.connection->get_buffered_body_size());
    EXPECT_TRUE(c.feed(":1}"));
    challenge = c.take_sent();
    EXPECT_EQ(0u, challenge.rfind("HTTP/1.1 401 Unauthorized\r\n", 0));
    EXPECT_NE(std::string::npos, challenge.find("stale=false"));
  }
  EXPECT_TRUE(c.handler.requests.empty());

  // control: the right digest for the fresh challenge is accepted
  EXPECT_TRUE(c.feed(json_rpc_head + digest_header(user, challenge, "POST", "/json_rpc") + "Content-Length: 7\r\n\r\n{\"a\":1}"));
  ASSERT_EQ(1u, c.handler.requests.size());
  EXPECT_EQ("{\"a\":1}", c.handler.requests.front().m_body);
}

TEST(HTTP, Server_Skips_Body_Of_Web_Page_Request)
{
  fed_connection c{boost::none};

  EXPECT_TRUE(c.feed(json_rpc_head + "Origin: https://evil.example\r\nContent-Length: 4\r\n\r\n{"));
  EXPECT_EQ(0u, c.connection->get_buffered_body_size());
  EXPECT_TRUE(c.feed("\"\"}"));
  EXPECT_EQ(0u, c.take_sent().rfind("HTTP/1.1 403 Forbidden\r\n", 0));
  EXPECT_TRUE(c.handler.requests.empty());

  // next request on the same connection is unaffected
  EXPECT_TRUE(c.feed(json_rpc_head + "Content-Length: 2\r\n\r\n{}"));
  ASSERT_EQ(1u, c.handler.requests.size());
  EXPECT_EQ("{}", c.handler.requests.front().m_body);
}

TEST(HTTP, Server_Still_Limits_Body_Of_Refused_Request)
{
  const http::login user{"foo", "bar"};
  fed_connection c{user};
  c.config.m_max_content_length = 1000;

  // a refused request cannot stream more than the size limit either
  EXPECT_FALSE(c.feed(json_rpc_head + "Content-Length: 5000\r\n\r\n"));
  EXPECT_TRUE(c.handler.requests.empty());
}

TEST(HTTP, Client_Keeps_Unknown_Header)
{
  test_http_client client;
  const bool result = client.test(
    "HTTP/1.1 200 OK\r\n"
    "X-Test: abc\r\n"
    "Content-Length: 0\r\n"
    "\r\n",
    std::chrono::milliseconds(1000)
  );

  ASSERT_TRUE(result);
  EXPECT_EQ(1u, client.headers_seen);
  ASSERT_EQ(1u, client.last_headers.m_header_info.m_etc_fields.size());
  EXPECT_STREQ("X-Test", client.last_headers.m_header_info.m_etc_fields.front().first.c_str());
  EXPECT_STREQ("abc", client.last_headers.m_header_info.m_etc_fields.front().second.c_str());
}

TEST(HTTP, Client_Rejects_Malformed_Response_Header)
{
  test_http_client client;
  const bool result = client.test(
    "HTTP/1.1 200 OK\r\n"
    "Bad Header Without Colon\r\n"
    "Content-Length: 0\r\n"
    "\r\n",
    std::chrono::milliseconds(1000)
  );

  EXPECT_FALSE(result);
  EXPECT_EQ(0u, client.headers_seen);
}

TEST(HTTP, Add_Field)
{
  std::string str{"leading text"};
  epee::net_utils::http::add_field(str, "foo", "bar");
  epee::net_utils::http::add_field(str, std::string("bar"), std::string("foo"));
  epee::net_utils::http::add_field(str, {"moarbars", "moarfoo"});

  EXPECT_STREQ("leading textfoo: bar\r\nbar: foo\r\nmoarbars: moarfoo\r\n", str.c_str());
}
