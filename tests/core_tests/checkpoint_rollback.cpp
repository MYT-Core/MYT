// Copyright (c) 2026, The MYT Project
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

#include "chaingen.h"
#include "checkpoint_rollback.h"
#include "checkpoints/checkpoints.h"

using namespace epee;
using namespace cryptonote;

gen_checkpoint_rollback::gen_checkpoint_rollback()
{
  REGISTER_CALLBACK("check_rollback", gen_checkpoint_rollback::check_rollback);
}

bool gen_checkpoint_rollback::generate(std::vector<test_event_entry>& events) const
{
  GENERATE_ACCOUNT(miner);
  MAKE_GENESIS_BLOCK(events, blk_0, miner, 1338224400);
  REWIND_BLOCKS_N(events, blk_12, blk_0, miner, 12);
  DO_CALLBACK(events, "check_rollback");
  return true;
}

bool gen_checkpoint_rollback::check_rollback(cryptonote::core& c, size_t ev_index, const std::vector<test_event_entry>& events)
{
  DEFINE_TESTS_ERROR_CONTEXT("gen_checkpoint_rollback::check_rollback");

  CHECK_EQ(13, c.get_current_blockchain_height());

  // A wrong hash at height 5 and the correct one at height 10: the chain must be
  // rolled back to height 3 and the checkpoint at 10 must not be looked up any more.
  crypto::hash wrong_hash = c.get_block_id_by_height(5);
  wrong_hash.data[0] ^= 0x01;
  checkpoints points;
  CHECK_TEST_CONDITION(points.add_checkpoint(5, string_tools::pod_to_hex(wrong_hash)));
  CHECK_TEST_CONDITION(points.add_checkpoint(10, string_tools::pod_to_hex(c.get_block_id_by_height(10))));

  bool threw = false;
  try
  {
    c.get_blockchain_storage().check_against_checkpoints(points, true);
  }
  catch (const std::exception &e)
  {
    MERROR("check_against_checkpoints threw: " << e.what());
    threw = true;
  }
  CHECK_TEST_CONDITION(!threw);
  CHECK_EQ(3, c.get_current_blockchain_height());

  // A table that matches the remaining chain changes nothing.
  checkpoints matching;
  CHECK_TEST_CONDITION(matching.add_checkpoint(1, string_tools::pod_to_hex(c.get_block_id_by_height(1))));
  c.get_blockchain_storage().check_against_checkpoints(matching, true);
  CHECK_EQ(3, c.get_current_blockchain_height());
  return true;
}
