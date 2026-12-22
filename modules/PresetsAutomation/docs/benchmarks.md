# Band codec cost

Run the standalone CMake Release target `test_PresetsAutomation --measure` on the control thread. Apple Clang 21, macOS arm64, steady clock, 100 warmups and 1,001 timed encode/decode pairs for 24 identified bands at 48 kHz gave 28,250 / 29,208 / 35,792 ns median / p99 / maximum. The slot-23 ID checksum was 26,424. Text retains independent readability and exact roundtrip. A binary alternative would require separate schema negotiation. No MPC timing or audio-thread use is implied.
