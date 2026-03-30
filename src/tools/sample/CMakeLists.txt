# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

add_quic_tool(quicsample sample.c)
quic_tool_warnings(quicsample)

add_quic_tool(sample_stub_test sample_stub_test.c)
quic_tool_warnings(sample_stub_test)
target_compile_definitions(sample_stub_test PRIVATE QUIC_API_ENABLE_INSECURE_FEATURES)
