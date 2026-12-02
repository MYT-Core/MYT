// Copyright (c) 2026, The MYT Project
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

#include <ctime>
#include "gtest/gtest.h"
#include "cryptonote_config.h"
#include "wallet/wallet2.h"

// A new wallet created while no daemon is reachable starts scanning at this estimate.
// On MYT mainnet it must never run ahead of the real chain, or the wallet would skip
// payments; v1.0.3 estimated millions of blocks from Monero's history.
TEST(wallet2, approximate_mainnet_height_stays_conservative)
{
  tools::wallet2 w(cryptonote::MAINNET);
  const uint64_t estimate = w.get_approximate_blockchain_height();

  const uint64_t anchor_height = 340000;
  const time_t anchor_time = 1796169600; // 2026-12-02 00:00:00 UTC
  const time_t now = time(NULL);
  const uint64_t elapsed = now > anchor_time ? static_cast<uint64_t>(now - anchor_time) : 0;

  // never below the anchor, never faster than one block per target interval
  ASSERT_GE(estimate, anchor_height);
  ASSERT_LE(estimate, anchor_height + elapsed / DIFFICULTY_TARGET_V2);
}
