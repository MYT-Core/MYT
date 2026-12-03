#!/usr/bin/env bash
# Runs the inherited unit tests without the ones that fail on MYT for known reasons.
# Usage: tests/myt/run_unit_tests.sh <cmake-build-dir> [extra gtest args]
#
# Every skipped test below is listed with its reason. They fail on v1.0.3-mainnet,
# v1.1.0-mainnet and v1.1.1-mainnet alike. A test that starts failing because of a
# change is a bug in the change: fix the change, never add the test here.
set -euo pipefail
BUILD_DIR="$(cd "${1:?usage: $0 <cmake-build-dir>}" && pwd -P)"
shift
SOURCE_DIR="$(cd "$(dirname "$0")/../.." && pwd -P)"

SKIP=(
  # Monero address test vectors: MYT uses its own address prefixes (55/56/57).
  get_account_address_as_str.works_correctly
  get_account_address_from_str.handles_valid_address
  uri.empty_description
  uri.empty_recipient_name
  uri.good_address
  uri.good_integrated_address
  uri.long_payment_id
  uri.non_alphanumeric_url_encoding
  uri.non_empty_description
  uri.non_empty_recipient_name
  uri.percent_without_url_encoding
  uri.truncated_url_encoding
  uri.unknown_parameter
  uri.unknown_parameters
  uri.url_encoded_once
  uri.url_encoding
  multisig.make_1_2
  multisig.make_1_3
  multisig.make_2_2
  multisig.make_2_3
  multisig.make_2_4
  multisig.make_2_4_boosting
  multisig.make_3_3
  # Monero emission and units: MYT has 9 decimals and a 5 MYT block reward with halvings.
  block_reward_and_already_generated_coins.correctly_steps_from_2_to_1
  block_reward_and_already_generated_coins.handles_first_values
  block_reward_and_already_generated_coins.handles_max
  parse_amount.handles_pos_0_000000000001
  parse_amount.handles_pos_0_0000000000010
  parse_amount.handles_pos_0_0000000000010000000000000000000000000
  parse_amount.handles_pos_0_000000000009
  parse_amount.handles_pos_0_0000000000090
  parse_amount.handles_pos_0_0000000000090000000000000000000000000
  parse_amount.handles_pos_1
  parse_amount.handles_pos_10
  parse_amount.handles_pos_100
  parse_amount.handles_pos_1000
  parse_amount.handles_pos_18446744_0737
  parse_amount.handles_pos_18446744_0737000
  parse_amount.handles_pos_18446744_07370000
  parse_amount.handles_pos_18446744_073700000
  parse_amount.handles_pos_18446744_0737000000000000000
  parse_amount.handles_pos_18446744_073709551615
  parse_amount.handles_pos_429496_7295
  parse_amount.handles_pos_6553_5
  fee_2021_scaling.rounding
  # Expects 12 decimals. In a full run it only passes when an earlier wallet_storage test has
  # loaded a Monero wallet file, which switches the process to 12 decimals.
  validate_parse_amount_case.validate_parse_amount
  # Wallet files in tests/data were created on Monero's chain (genesis mismatch on MYT).
  Serialization.portability_wallet
  wallet_storage.change_password_different_file
  wallet_storage.change_password_same_file
  wallet_storage.store_to_file2file
  # Decoy selection expectations assume Monero's 120 s blocks; MYT targets 60 s.
  select_outputs.gamma
  # Need public DNS and resolve Monero domains.
  DNSResolver.DNSSECFailure
  DNSResolver.DNSSECSuccess
  DNSResolver.GetTXTRecord
  DNSResolver.IPv4Success
  AddressFromURL.Failure
  AddressFromURL.Success
)

FILTER="-$(IFS=:; echo "${SKIP[*]}")"
cd "${BUILD_DIR}"
if [[ ! -x tests/unit_tests/unit_tests ]]; then
  echo "unit_tests not built in ${BUILD_DIR} (build the unit_tests and test_notifier targets)"
  exit 1
fi
# notify.works runs ./tests/unit_tests/test_notifier relative to the build directory.
exec tests/unit_tests/unit_tests --data-dir "${SOURCE_DIR}/tests/data" --gtest_filter="${FILTER}" "$@"
