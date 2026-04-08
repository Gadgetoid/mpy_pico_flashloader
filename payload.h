/*
Payload offset, address into flash.
Must be a multiple of 4096 (flash block size)
*/
const uint32_t payload_offset = 0;
extern const char _binary_payload_bin_start[];
extern const char _binary_payload_bin_end[];
