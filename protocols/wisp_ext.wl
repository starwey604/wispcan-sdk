// SPDX-License-Identifier: Apache-2.0
version 1;

// Positive RPC rejections. Zero means success; Wirelink errors are negative.
enum WispStatus @id(100) {
  WISP_BAD_PARAM = 1;
  WISP_BAD_STATE = 2;
  WISP_BAD_SEQ = 3;
  WISP_BAD_HEADER = 4;
  WISP_CAN_ACTIVE = 5;
  WISP_FLASH_ERR = 6;
  WISP_CRC_MISMATCH = 7;
  WISP_BOOT_MARK_ERR = 8;
  WISP_BUSY = 9;
  WISP_NET_DOWN = 10;
  WISP_IO_ERR = 11;
  WISP_NOT_SUPPORTED = 12;
  WISP_ABORTED = 13; // last_err only
}

// Extend via new bits and optional fields, keeping existing IDs and bounds.
enum CapabilityFlag @id(101) {
  WISP_CAP_CAN_FD = 1;
  WISP_CAP_HW_TIMESTAMP = 2;
  WISP_CAP_ISO_POWER_GATE = 4;
  WISP_CAP_PERIODIC_TX = 8;
  WISP_CAP_LINK_DIAG = 16;
  WISP_CAP_MCUBOOT_INFO = 32;
  // Bits 6..7 reserved for encrypted OTA and WispScope.
  WISP_CAP_FW_OTA = 512;
  WISP_CAP_BULK_STREAM = 256;
  WISP_CAP_HW_FILTER_EXT = 1024;
  WISP_CAP_CLOCK_SYNC = 2048;
  WISP_CAP_ALIAS_STORE = 4096;
}
enum SlotFlag @id(102) {
  WISP_SLOT_ENABLED = 1;
  WISP_SLOT_IDE = 2;
  WISP_SLOT_FDF = 4;
  WISP_SLOT_BRS = 8;
  WISP_SLOT_RTR = 16;
  WISP_SLOT_FAILSAFE = 32;
  WISP_SLOT_ONESHOT = 64;
}
enum SchedAction @id(103) {
  WISP_SCHED_STOP = 0;
  WISP_SCHED_START = 1;
  WISP_SCHED_CLEAR = 2;
}
enum OtaState @id(104) {
  WISP_OTA_IDLE = 0;
  WISP_OTA_RECEIVING = 1;
  WISP_OTA_READY = 2;
  WISP_OTA_ERROR = 3;
}

// Wirelink v1 routes by message ID: even empty requests and acknowledgments
// must be distinct across RPCs. Request IDs retain the original op numbers.
message GetCapabilitiesRequest @id(1) {}
message Capabilities @id(257) {
  uint32 caps_flags @id(1);
  uint8 fw_major @id(2);
  uint8 fw_minor @id(3);
  uint8 fw_patch @id(4);
  uint8 max_sched_slots @id(5);
  uint8 max_can_channels @id(6);
  uint32 can_core_clk_hz @id(7);
  uint32 timestamp_hz @id(8);
  uint32 pma_bytes @id(9);
  uint32 flash_slot_bytes @id(10);
  uint32 sram_bytes @id(11);
  uint16 max_ota_chunk_bytes @id(12);
}
message GetDeviceInfoRequest @id(2) {}
message DeviceInfo @id(258) {
  bytes<12> uid @id(1);
  bool img_confirmed @id(2);
  uint8 active_slot @id(3);
  uint64 uptime_ms @id(4);
  uint32 timestamp_us @id(5);
  uint32 reset_count @id(6); // zero if unavailable
  optional string<32> alias @id(7);
}
message LinkDiagRequest @id(3) { uint8 channel @id(1); }
message LinkDiag @id(259) {
  uint8 channel @id(1);
  uint8 can_state @id(2); // active, warning, passive, bus-off, stopped
  uint8 tx_err_cnt @id(3);
  uint8 rx_err_cnt @id(4);
  bool iso_en_active @id(5);
  bool channel_started @id(6);
  uint8 sched_active_mask @id(7);
  uint32 sched_tx_ok @id(8);
  uint32 sched_tx_err @id(9);
  uint32 rx_overruns @id(10);
  optional uint8 tdcv @id(11);
  optional uint8 lec @id(12);
  optional uint8 dlec @id(13);
  optional uint32 tx_drops @id(14);
}
message EchoRequest @id(15) { bytes<64> data @id(1); }
message EchoPayload @id(271) { bytes<64> data @id(1); }

message SchedSetRequest @id(16) {
  uint8 slot @id(1); // 0..7 on FD
  uint8 channel @id(2);
  uint8 flags @id(3);
  uint8 dlc @id(4);
  uint32 period_us @id(5); // 500..10000000
  uint32 can_id @id(6);
  bytes<64> data @id(7);
  optional uint32 phase_us @id(8);
}
message SchedSetResponse @id(272) {}
message SchedSlotRequest @id(17) { uint8 slot @id(1); }
message SchedSlotStatus @id(273) {
  SchedSetRequest cfg @id(1);
  uint32 tx_ok @id(2);
  uint32 tx_err @id(3);
}
message SchedCtrlRequest @id(18) {
  SchedAction action @id(1);
  uint8 slot_mask @id(2);
}
message SchedCtrlResponse @id(274) {}

message ImageVersion @id(105) {
  uint8 major @id(1);
  uint8 minor @id(2);
  uint16 revision @id(3);
  uint32 build_num @id(4);
}
message OtaInfoRequest @id(32) {}
message OtaInfoResponse @id(288) {
  OtaState state @id(1);
  uint8 last_err @id(2); // 0 or WispStatus
  bool img_confirmed @id(3);
  uint8 swap_type @id(4);
  bool slot1_valid @id(5);
  bool reboot_pending @id(6);
  uint16 max_chunk_bytes @id(7);
  uint32 max_image_bytes @id(8);
  uint32 erase_block_bytes @id(9);
  uint32 expected_size @id(10);
  uint32 bytes_written @id(11);
  uint32 expected_crc32 @id(12);
  uint32 actual_crc32 @id(13);
  ImageVersion slot0_ver @id(14);
  ImageVersion slot1_ver @id(15);
  uint32 slot1_img_size @id(16);
}
message OtaBeginRequest @id(33) {
  uint32 image_size @id(1);
  uint32 crc32 @id(2);
  uint32 flags @id(3); // zero
}
message OtaBeginResponse @id(289) {}
message OtaWriteRequest @id(34) {
  uint32 seq @id(1); // sequential from zero
  bytes<192> data @id(2);
}
message OtaWriteResponse @id(290) {}
message OtaFinishRequest @id(35) { bool permanent @id(1); }
message OtaFinishResponse @id(291) {}
message OtaAbortRequest @id(36) {}
message OtaAbortResponse @id(292) {}
message OtaConfirmRequest @id(37) {}
message OtaConfirmResponse @id(293) {}
message RebootRequest @id(38) { uint8 mode @id(1); } // zero: detach and cold reset
message RebootResponse @id(294) {}

enum CanTdcMode @id(106) {
  WISP_TDC_AUTO = 0;
  WISP_TDC_MANUAL = 1;
  WISP_TDC_OFF = 2;
}
enum CanModeFlag @id(107) {
  WISP_CAN_MODE_FD = 1;
  WISP_CAN_MODE_LOOPBACK = 2;
  WISP_CAN_MODE_LISTEN_ONLY = 4;
  WISP_CAN_MODE_ONE_SHOT = 8;
  WISP_CAN_MODE_TX_FIFO_ORDER = 16;
  WISP_CAN_MODE_AUTO_RECOVER = 32;
  WISP_CAN_MODE_ERR_EVENTS = 64;
}
enum CanCtrlAction @id(108) {
  WISP_CAN_CTRL_RECOVER = 0;
  WISP_CAN_CTRL_ABORT_TX = 1;
  WISP_CAN_CTRL_RESET_STATS = 2;
}
message CanSetTimingRequest @id(48) {
  uint8 channel @id(1);
  uint32 nom_prop_seg @id(2);
  uint32 nom_phase_seg1 @id(3);
  uint32 nom_phase_seg2 @id(4);
  uint32 nom_sjw @id(5);
  uint32 nom_brp @id(6);
  bool fd_en @id(7);
  uint32 data_prop_seg @id(8);
  uint32 data_phase_seg1 @id(9);
  uint32 data_phase_seg2 @id(10);
  uint32 data_sjw @id(11);
  uint32 data_brp @id(12);
  CanTdcMode tdc_mode @id(13);
  uint8 tdco @id(14);
  uint8 tdcf @id(15);
}
message CanSetTimingResponse @id(304) {}
message CanSetModeRequest @id(49) {
  uint8 channel @id(1);
  bool start @id(2);
  uint32 flags @id(3);
}
message CanSetModeResponse @id(305) {}
message CanControlRequest @id(50) {
  uint8 channel @id(1);
  CanCtrlAction action @id(2);
}
message CanControlResponse @id(306) {}
message StreamSetConfigRequest @id(51) {
  uint16 flush_us @id(1);
  uint16 max_batch_bytes @id(2);
  bool default_tx_echo @id(3);
  uint16 watchdog_ms @id(4);
  uint16 fifo1_flush_us @id(5);
}
message StreamSetConfigResponse @id(307) {}
// rules: 12-byte LE entries: flags, three reserved bytes, id1:u32, id2:u32.
// flags[1:0] = RANGE/DUAL/MASK/DISABLED; [3:2] = FIFO0/FIFO1/REJECT.
// gfc_flags: ANFS[1:0], ANFE[3:2], RRFS[4], RRFE[5].
message FilterSetRequest @id(52) {
  uint8 channel @id(1);
  bool clear_all @id(2);
  uint8 gfc_flags @id(3);
  bool is_ext @id(4);
  uint8 offset @id(5);
  bytes<192> rules @id(6);
}
message FilterSetResponse @id(308) {}
message FilterGetRequest @id(53) {
  uint8 channel @id(1);
  bool is_ext @id(2);
  uint8 offset @id(3);
  uint8 count @id(4);
}
message FilterGetResponse @id(309) {
  uint8 max_std @id(1);
  uint8 max_ext @id(2);
  uint8 gfc_flags @id(3);
  bytes<192> rules @id(4);
}
message GetClockSyncRequest @id(54) {}
message ClockSyncResponse @id(310) {
  uint32 now_tim9_us @id(1);
  uint16 sof_fnr @id(2);
  uint32 sof_tim9_us @id(3);
  uint32 sof_count @id(4);
}
// Absent = unchanged. Identify: 0 stops, 65535 continuous, otherwise milliseconds.
// An explicitly empty alias clears storage.
message DeviceControlRequest @id(55) {
  optional uint16 identify_ms @id(1);
  optional string<32> set_alias @id(2);
}
message DeviceControlResponse @id(311) {}

rpc CanSetTiming(CanSetTimingRequest) -> CanSetTimingResponse;
rpc CanSetMode(CanSetModeRequest) -> CanSetModeResponse;
rpc CanControl(CanControlRequest) -> CanControlResponse;
rpc StreamSetConfig(StreamSetConfigRequest) -> StreamSetConfigResponse;
rpc FilterSet(FilterSetRequest) -> FilterSetResponse;
rpc FilterGet(FilterGetRequest) -> FilterGetResponse;
rpc GetClockSync(GetClockSyncRequest) -> ClockSyncResponse;
rpc DeviceControl(DeviceControlRequest) -> DeviceControlResponse;
rpc GetCapabilities(GetCapabilitiesRequest) -> Capabilities;
rpc GetDeviceInfo(GetDeviceInfoRequest) -> DeviceInfo;
rpc GetLinkDiag(LinkDiagRequest) -> LinkDiag;
rpc Echo(EchoRequest) -> EchoPayload;
rpc SchedSet(SchedSetRequest) -> SchedSetResponse;
rpc SchedGet(SchedSlotRequest) -> SchedSlotStatus;
rpc SchedCtrl(SchedCtrlRequest) -> SchedCtrlResponse;
rpc OtaInfo(OtaInfoRequest) -> OtaInfoResponse;
rpc OtaBegin(OtaBeginRequest) -> OtaBeginResponse;
rpc OtaWrite(OtaWriteRequest) -> OtaWriteResponse;
rpc OtaFinish(OtaFinishRequest) -> OtaFinishResponse;
rpc OtaAbort(OtaAbortRequest) -> OtaAbortResponse;
rpc OtaConfirm(OtaConfirmRequest) -> OtaConfirmResponse;
rpc Reboot(RebootRequest) -> RebootResponse;

node wisp_device {
  handlers = static;
  on_session_open = wisp_session_open;
  session_role = server;
  framing = native;
  lease_ms = 2000;
  rx_slots = 2;
  tx_reply_slots = 1;
  max_payload = 252;
  serve GetCapabilities;
  serve GetDeviceInfo;
  serve GetLinkDiag;
  serve Echo;
  serve SchedSet;
  serve SchedGet;
  serve SchedCtrl;
  serve OtaInfo;
  serve OtaBegin;
  serve OtaWrite;
  serve OtaFinish;
  serve OtaAbort;
  serve OtaConfirm;
  serve Reboot;
  serve CanSetTiming;
  serve CanSetMode;
  serve CanControl;
  serve StreamSetConfig;
  serve FilterSet;
  serve FilterGet;
  serve GetClockSync;
  serve DeviceControl;
}

node wisp_host {
  session_role = client;
  framing = native;
  lease_ms = 2000;
  max_payload = 252;
  call GetCapabilities;
  call GetDeviceInfo;
  call GetLinkDiag;
  call Echo;
  call SchedSet;
  call SchedGet;
  call SchedCtrl;
  call OtaInfo;
  call OtaBegin;
  call OtaWrite;
  call OtaFinish;
  call OtaAbort;
  call OtaConfirm;
  call Reboot;
  call CanSetTiming;
  call CanSetMode;
  call CanControl;
  call StreamSetConfig;
  call FilterSet;
  call FilterGet;
  call GetClockSync;
  call DeviceControl;
}
