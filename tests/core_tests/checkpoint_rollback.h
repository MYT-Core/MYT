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

#pragma once
#include "chaingen.h"

// A local chain that conflicts with an enforced checkpoint is rolled back to two
// blocks before that checkpoint. Later checkpoints must then be skipped instead of
// looked up in the shortened chain (which threw BLOCK_DNE before MYT Core 1.1.1).
class gen_checkpoint_rollback : public test_chain_unit_base
{
public:
  gen_checkpoint_rollback();
  bool generate(std::vector<test_event_entry>& events) const;
  bool check_rollback(cryptonote::core& c, size_t ev_index, const std::vector<test_event_entry>& events);
};
