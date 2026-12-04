#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "modbus_rtu.h"

static int assert_true(int condition, const char *message) {
  if (!condition) {
    fprintf(stderr, "%s\n", message);
    return 1;
  }

  return 0;
}

static int test_crc16_matches_modbus_reference(void) {
  static const uint8_t request[] = {0x01u, 0x03u, 0x00u, 0x00u,
                                    0x00u, 0x0Au};

  if (assert_true(ModbusRtu_CalculateCrc16(request, (uint16_t)sizeof(request)) ==
                      0xCDC5u,
                  "expected CRC16 for 01 03 00 00 00 0A to be 0xCDC5")) {
    return 1;
  }

  return 0;
}

static int test_receiver_accepts_valid_local_frame(void) {
  ModbusRtuReceiver receiver;
  uint8_t ringBuffer[16] = {0x01u, 0x03u, 0x00u, 0x00u,
                            0x00u, 0x0Au, 0xC5u, 0xCDu};
  uint8_t frameBuffer[16] = {0};
  ModbusRtuFrameStatus status;

  ModbusRtuReceiver_Init(&receiver, 0x01u, (uint16_t)sizeof(ringBuffer), 0u);
  ModbusRtuReceiver_ObserveWriteOffset(&receiver, 1u);
  ModbusRtuReceiver_ObserveWriteOffset(&receiver, 8u);
  status = ModbusRtuReceiver_OnFrameTimeout(&receiver, 8u, ringBuffer,
                                            frameBuffer,
                                            (uint16_t)sizeof(frameBuffer));

  if (assert_true(receiver.state == MODBUS_RTU_RX_STATE_FRAME_READY,
                  "expected state to enter FRAME_READY after timeout")) {
    return 1;
  }

  if (assert_true(status == MODBUS_RTU_FRAME_STATUS_OK,
                  "expected valid local frame status")) {
    return 1;
  }

  if (assert_true(receiver.frameLength == 8u,
                  "expected frame length to match 8-byte request")) {
    return 1;
  }

  if (assert_true(memcmp(frameBuffer, ringBuffer, 8u) == 0,
                  "expected frame bytes copied from ring buffer")) {
    return 1;
  }

  return 0;
}

static int test_receiver_rejects_crc_error(void) {
  ModbusRtuReceiver receiver;
  uint8_t ringBuffer[16] = {0x01u, 0x03u, 0x00u, 0x00u,
                            0x00u, 0x0Au, 0xC5u, 0x00u};
  uint8_t frameBuffer[16] = {0};
  ModbusRtuFrameStatus status;

  ModbusRtuReceiver_Init(&receiver, 0x01u, (uint16_t)sizeof(ringBuffer), 0u);
  ModbusRtuReceiver_ObserveWriteOffset(&receiver, 8u);
  status = ModbusRtuReceiver_OnFrameTimeout(&receiver, 8u, ringBuffer,
                                            frameBuffer,
                                            (uint16_t)sizeof(frameBuffer));

  if (assert_true(status == MODBUS_RTU_FRAME_STATUS_CRC_ERROR,
                  "expected CRC error status")) {
    return 1;
  }

  return 0;
}

static int test_receiver_marks_address_mismatch(void) {
  ModbusRtuReceiver receiver;
  uint8_t ringBuffer[16] = {0x01u, 0x03u, 0x00u, 0x00u,
                            0x00u, 0x0Au, 0xC5u, 0xCDu};
  uint8_t frameBuffer[16] = {0};
  ModbusRtuFrameStatus status;

  ModbusRtuReceiver_Init(&receiver, 0x02u, (uint16_t)sizeof(ringBuffer), 0u);
  ModbusRtuReceiver_ObserveWriteOffset(&receiver, 8u);
  status = ModbusRtuReceiver_OnFrameTimeout(&receiver, 8u, ringBuffer,
                                            frameBuffer,
                                            (uint16_t)sizeof(frameBuffer));

  if (assert_true(status == MODBUS_RTU_FRAME_STATUS_ADDRESS_MISMATCH,
                  "expected address mismatch status")) {
    return 1;
  }

  return 0;
}

static int test_receiver_handles_ring_wrap(void) {
  ModbusRtuReceiver receiver;
  uint8_t ringBuffer[16] = {0};
  uint8_t frameBuffer[16] = {0};
  static const uint8_t expectedFrame[] = {0x01u, 0x03u, 0x00u, 0x00u,
                                          0x00u, 0x0Au, 0xC5u, 0xCDu};
  ModbusRtuFrameStatus status;

  memcpy(&ringBuffer[12], expectedFrame, 4u);
  memcpy(&ringBuffer[0], &expectedFrame[4], 4u);

  ModbusRtuReceiver_Init(&receiver, 0x01u, (uint16_t)sizeof(ringBuffer), 12u);
  ModbusRtuReceiver_ObserveWriteOffset(&receiver, 0u);
  ModbusRtuReceiver_ObserveWriteOffset(&receiver, 4u);
  status = ModbusRtuReceiver_OnFrameTimeout(&receiver, 4u, ringBuffer,
                                            frameBuffer,
                                            (uint16_t)sizeof(frameBuffer));

  if (assert_true(status == MODBUS_RTU_FRAME_STATUS_OK,
                  "expected wrapped frame to stay valid")) {
    return 1;
  }

  if (assert_true(memcmp(frameBuffer, expectedFrame, sizeof(expectedFrame)) == 0,
                  "expected wrapped frame bytes in linear buffer")) {
    return 1;
  }

  return 0;
}

static int test_receiver_accepts_full_ring_without_intermediate_poll(void) {
  ModbusRtuReceiver receiver;
  uint8_t ringBuffer[8] = {0x01u, 0x03u, 0x00u, 0x00u,
                           0x00u, 0x0Au, 0xC5u, 0xCDu};
  uint8_t frameBuffer[8] = {0};
  ModbusRtuFrameStatus status;

  ModbusRtuReceiver_Init(&receiver, 0x01u, (uint16_t)sizeof(ringBuffer), 0u);
  ModbusRtuReceiver_ObserveWriteOffsetWithWraps(&receiver, 0u, 1u);
  status = ModbusRtuReceiver_OnFrameTimeout(&receiver, 0u, ringBuffer,
                                            frameBuffer,
                                            (uint16_t)sizeof(frameBuffer));

  if (assert_true(status == MODBUS_RTU_FRAME_STATUS_OK,
                  "expected a full-ring frame to stay valid")) {
    return 1;
  }

  if (assert_true(receiver.frameLength == (uint16_t)sizeof(ringBuffer),
                  "expected full-ring frame length to be preserved")) {
    return 1;
  }

  return 0;
}

static int test_receiver_reports_overflow_after_full_ring_plus_extra_bytes(void) {
  ModbusRtuReceiver receiver;
  uint8_t ringBuffer[8] = {0x03u, 0x00u, 0x00u, 0x00u,
                           0x0Au, 0xC5u, 0xCDu, 0x01u};
  uint8_t frameBuffer[8] = {0};
  ModbusRtuFrameStatus status;

  ModbusRtuReceiver_Init(&receiver, 0x01u, (uint16_t)sizeof(ringBuffer), 0u);
  ModbusRtuReceiver_ObserveWriteOffsetWithWraps(&receiver, 1u, 1u);
  status = ModbusRtuReceiver_OnFrameTimeout(&receiver, 1u, ringBuffer,
                                            frameBuffer,
                                            (uint16_t)sizeof(frameBuffer));

  if (assert_true(status == MODBUS_RTU_FRAME_STATUS_BUFFER_OVERFLOW,
                  "expected frame longer than ring buffer to overflow")) {
    return 1;
  }

  return 0;
}

static int test_receiver_marks_broadcast_frame(void) {
  ModbusRtuReceiver receiver;
  uint8_t ringBuffer[16] = {0x00u, 0x03u, 0x00u, 0x00u,
                            0x00u, 0x0Au, 0xC4u, 0x1Cu};
  uint8_t frameBuffer[16] = {0};
  ModbusRtuFrameStatus status;

  ModbusRtuReceiver_Init(&receiver, 0x01u, (uint16_t)sizeof(ringBuffer), 0u);
  ModbusRtuReceiver_ObserveWriteOffset(&receiver, 8u);
  status = ModbusRtuReceiver_OnFrameTimeout(&receiver, 8u, ringBuffer,
                                            frameBuffer,
                                            (uint16_t)sizeof(frameBuffer));

  if (assert_true(status == MODBUS_RTU_FRAME_STATUS_BROADCAST,
                  "expected broadcast frame status")) {
    return 1;
  }

  return 0;
}

static int test_frame_event_queue_preserves_order(void) {
  ModbusRtuFrameEventQueue queue;
  ModbusRtuFrameEvent event;

  ModbusRtuFrameEventQueue_Init(&queue);
  if (assert_true(ModbusRtuFrameEventQueue_Push(&queue, 8u, 1u),
                  "expected first frame event push to succeed")) {
    return 1;
  }

  if (assert_true(ModbusRtuFrameEventQueue_Push(&queue, 16u, 0u),
                  "expected second frame event push to succeed")) {
    return 1;
  }

  if (assert_true(ModbusRtuFrameEventQueue_Pop(&queue, &event),
                  "expected first frame event pop to succeed")) {
    return 1;
  }

  if (assert_true((event.frameEndOffset == 8u) && (event.wrapCount == 1u),
                  "expected first popped frame event to match FIFO order")) {
    return 1;
  }

  if (assert_true(ModbusRtuFrameEventQueue_Pop(&queue, &event),
                  "expected second frame event pop to succeed")) {
    return 1;
  }

  if (assert_true((event.frameEndOffset == 16u) && (event.wrapCount == 0u),
                  "expected second popped frame event to match FIFO order")) {
    return 1;
  }

  if (assert_true(!ModbusRtuFrameEventQueue_Pop(&queue, &event),
                  "expected queue to be empty after both events pop")) {
    return 1;
  }

  return 0;
}

static int test_frame_event_queue_reports_overflow(void) {
  ModbusRtuFrameEventQueue queue;
  uint8_t index;

  ModbusRtuFrameEventQueue_Init(&queue);
  for (index = 0u; index < MODBUS_RTU_FRAME_EVENT_QUEUE_CAPACITY; index++) {
    if (assert_true(ModbusRtuFrameEventQueue_Push(&queue, (uint16_t)(index + 1u),
                                                  0u),
                    "expected queue fill pushes to succeed")) {
      return 1;
    }
  }

  if (assert_true(!ModbusRtuFrameEventQueue_Push(&queue, 99u, 0u),
                  "expected push beyond queue capacity to fail")) {
    return 1;
  }

  if (assert_true(ModbusRtuFrameEventQueue_HasOverflowed(&queue),
                  "expected queue overflow flag after push past capacity")) {
    return 1;
  }

  ModbusRtuFrameEventQueue_ClearOverflow(&queue);
  if (assert_true(!ModbusRtuFrameEventQueue_HasOverflowed(&queue),
                  "expected queue overflow flag to clear")) {
    return 1;
  }

  return 0;
}

int main(void) {
  int failed = 0;

  failed |= test_crc16_matches_modbus_reference();
  failed |= test_receiver_accepts_valid_local_frame();
  failed |= test_receiver_rejects_crc_error();
  failed |= test_receiver_marks_address_mismatch();
  failed |= test_receiver_handles_ring_wrap();
  failed |= test_receiver_accepts_full_ring_without_intermediate_poll();
  failed |= test_receiver_reports_overflow_after_full_ring_plus_extra_bytes();
  failed |= test_receiver_marks_broadcast_frame();
  failed |= test_frame_event_queue_preserves_order();
  failed |= test_frame_event_queue_reports_overflow();

  if (failed != 0) {
    return 1;
  }

  printf("modbus_rtu_test: ok\n");
  return 0;
}