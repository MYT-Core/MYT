// Copyright (c) 2026, MYT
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

// Feeds arbitrary bytes to the RPC server's HTTP connection handler (request line, header, body,
// browser filter, digest authentication), split into chunks as they could arrive from the network.
// Input: byte 0 = options (bit 0: login required, bit 1: an origin is allowed), byte 1 = chunk size,
// rest = the bytes received on one connection.

#include <cstring>
#include <algorithm>
#include <cstdlib>
#include "include_base_utils.h"
#include "net/http_protocol_handler.h"
#include "net/net_utils_base.h"
#include "fuzzer.h"

namespace
{
  namespace http = epee::net_utils::http;
  using context_t = epee::net_utils::connection_context_base;

  class null_endpoint final : public epee::net_utils::i_service_endpoint
  {
  public:
    bool do_send(epee::byte_slice message) override { sent += message.size(); return true; }
    bool close(const bool) override { return true; }
    bool send_done() override { return true; }
    bool call_run_once_service_io() override { return true; }
    bool request_callback() override { return true; }
    boost::asio::io_context& get_io_context() override { return io_context; }
    bool add_ref() override { return true; }
    bool release() override { return true; }

    boost::asio::io_context io_context;
    std::size_t sent = 0;
  };

  class ok_handler final : public http::i_http_server_handler<context_t>
  {
  public:
    bool handle_http_request(const http::http_request_info& query, http::http_response_info& response, context_t&) override
    {
      if (query.m_body.size() > max_body)
        std::abort(); // the size limit was bypassed (exceptions would be swallowed by the harness)
      response.m_response_code = 200;
      response.m_response_comment = "OK";
      response.m_body = "{}";
      return true;
    }
    std::size_t max_body = 0;
  };

  void fixed_rng(std::size_t len, std::uint8_t* out)
  {
    std::memset(out, 0x5a, len); // reproducible nonces
  }
}

BEGIN_INIT_SIMPLE_FUZZER()
END_INIT_SIMPLE_FUZZER()

BEGIN_SIMPLE_FUZZER()
  if (len >= 2)
  {
    const std::uint8_t options = buf[0];
    const std::size_t chunk = buf[1] % 64 + 1;
    buf += 2;
    std::size_t left = len - 2;

    ok_handler handler;
    null_endpoint endpoint;
    context_t context;
    http::custum_handler_config<context_t> config;
    config.m_phandler = &handler;
    config.rng = fixed_rng;
    config.m_max_content_length = 4096;
    handler.max_body = config.m_max_content_length;
    if (options & 1)
      config.m_user = http::login{"user", "pass"};
    if (options & 2)
      config.m_access_control_origins = {"http://wallet.example"};

    http::http_custom_handler<context_t> connection{&endpoint, config, context};
    while (left)
    {
      const std::size_t size = std::min(chunk, left);
      const bool keep = connection.handle_recv(buf, size);
      if (connection.get_buffered_body_size() > config.m_max_content_length)
        std::abort(); // more body held in memory than the size limit allows
      if (!keep)
        break;
      buf += size;
      left -= size;
    }
  }
END_SIMPLE_FUZZER()
