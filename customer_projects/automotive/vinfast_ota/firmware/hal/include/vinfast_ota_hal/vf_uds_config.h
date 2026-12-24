/**
 * @file vf_uds_config.h
 * @brief Protocol constants for DoIP (ISO 13400-2:2019) and UDS (ISO 14229-1)
 * plus configurable VinFast PoC OEM RoutineControl identifiers.
 *
 * Zero vendor SDK or hardware register dependencies. Compatible with C11/C17
 * and C++17/20.
 */

#ifndef VINFAST_OTA_HAL_VF_UDS_CONFIG_H_
#define VINFAST_OTA_HAL_VF_UDS_CONFIG_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================= */
/* DoIP (ISO 13400-2:2019) Constants                                         */
/* ========================================================================= */

/** @brief DoIP protocol version byte for ISO 13400-2:2019. */
#define VF_DOIP_PROTOCOL_VERSION (0x03U)

/** @brief Bitwise inverse of VF_DOIP_PROTOCOL_VERSION (~0x03U & 0xFFU). */
#define VF_DOIP_PROTOCOL_VERSION_INV (0xFCU)

/** @brief Fixed DoIP generic header length in bytes. */
#define VF_DOIP_HEADER_BYTES (8U)

/** @brief IANA UDP discovery port for DoIP (doip-disc). */
#define VF_DOIP_UDP_DISCOVERY_PORT (13400U)

/** @brief IANA TCP unsecured diagnostic data port for DoIP (doip-data). */
#define VF_DOIP_TCP_PORT_UNSECURED (13400U)

/** @brief IANA TCP TLS-secured diagnostic data port for DoIP. */
#define VF_DOIP_TCP_PORT_TLS (3496U)

/** @brief DoIP payload type: generic header negative acknowledge. */
#define VF_DOIP_PT_GENERIC_HEADER_NACK (0x0000U)

/** @brief DoIP payload type: vehicle identification request. */
#define VF_DOIP_PT_VEHICLE_ID_REQ (0x0001U)

/** @brief DoIP payload type: vehicle announcement / identification response. */
#define VF_DOIP_PT_VEHICLE_ANNOUNCEMENT (0x0004U)

/** @brief DoIP payload type: routing activation request. */
#define VF_DOIP_PT_ROUTING_ACT_REQ (0x0005U)

/** @brief DoIP payload type: routing activation response. */
#define VF_DOIP_PT_ROUTING_ACT_RESP (0x0006U)

/** @brief DoIP payload type: alive check request. */
#define VF_DOIP_PT_ALIVE_CHECK_REQ (0x0007U)

/** @brief DoIP payload type: alive check response. */
#define VF_DOIP_PT_ALIVE_CHECK_RESP (0x0008U)

/** @brief DoIP payload type: diagnostic message (UDS carrier). */
#define VF_DOIP_PT_DIAG_MSG (0x8001U)

/** @brief DoIP payload type: diagnostic message positive acknowledgement. */
#define VF_DOIP_PT_DIAG_MSG_POS_ACK (0x8002U)

/** @brief DoIP payload type: diagnostic message negative acknowledgement. */
#define VF_DOIP_PT_DIAG_MSG_NEG_ACK (0x8003U)

/** @brief Generic header NACK codes (ISO 13400-2). */
#define VF_DOIP_NACK_INCORRECT_PATTERN (0x00U)
#define VF_DOIP_NACK_UNKNOWN_PAYLOAD_TYPE (0x01U)
#define VF_DOIP_NACK_MESSAGE_TOO_LARGE (0x02U)
#define VF_DOIP_NACK_OUT_OF_MEMORY (0x03U)
#define VF_DOIP_NACK_INVALID_PAYLOAD_LEN (0x04U)

/** @brief Routing activation type: default. */
#define VF_DOIP_ACT_TYPE_DEFAULT (0x00U)

/** @brief Routing activation response codes (ISO 13400-2). */
#define VF_DOIP_RA_DENIED_UNKNOWN_SA (0x00U)
#define VF_DOIP_RA_DENIED_REQUIRES_TLS (0x07U)
#define VF_DOIP_RA_SUCCESS (0x10U)

/** @brief Diagnostic message negative ACK codes (ISO 13400-2). */
#define VF_DOIP_DIAG_NACK_INVALID_SA (0x02U)
#define VF_DOIP_DIAG_NACK_UNKNOWN_TA (0x03U)
#define VF_DOIP_DIAG_NACK_MSG_TOO_LARGE (0x04U)
#define VF_DOIP_DIAG_NACK_OUT_OF_MEMORY (0x05U)
#define VF_DOIP_DIAG_NACK_TARGET_UNREACHABLE (0x06U)
#define VF_DOIP_DIAG_NACK_UNKNOWN_NETWORK (0x07U)
#define VF_DOIP_DIAG_NACK_TRANSPORT_ERR (0x08U)

/** @brief ECU logical address range and default PoC address. */
#define VF_DOIP_ECU_ADDR_MIN (0x0001U)
#define VF_DOIP_ECU_ADDR_MAX (0x0DFFU)
#define VF_DOIP_ECU_ADDR_DEFAULT (0x0100U)

/** @brief External/Master tester logical address range and default PoC address. */
#define VF_DOIP_TESTER_ADDR_MIN (0x0E00U)
#define VF_DOIP_TESTER_ADDR_MAX (0x0FFFU)
#define VF_DOIP_TESTER_ADDR_DEFAULT (0x0E00U)

/** @brief DoIP TCP initial inactivity timer (ms) before routing activation. */
#define VF_DOIP_T_TCP_INITIAL_INACTIVITY_MS (2000U)

/** @brief DoIP TCP general inactivity timer (ms) after routing activation. */
#define VF_DOIP_T_TCP_GENERAL_INACTIVITY_MS (300000U)

/** @brief DoIP alive check response timeout (ms). */
#define VF_DOIP_T_TCP_ALIVE_CHECK_MS (500U)

/* ========================================================================= */
/* UDS (ISO 14229-1) Service IDs & Sub-functions                             */
/* ========================================================================= */

#define VF_UDS_SID_DIAG_SESSION_CTRL (0x10U)
#define VF_UDS_SID_ECU_RESET (0x11U)
#define VF_UDS_SID_SECURITY_ACCESS (0x27U)
#define VF_UDS_SID_AUTHENTICATION (0x29U)
#define VF_UDS_SID_ROUTINE_CONTROL (0x31U)
#define VF_UDS_SID_REQUEST_DOWNLOAD (0x34U)
#define VF_UDS_SID_TRANSFER_DATA (0x36U)
#define VF_UDS_SID_REQUEST_TRANSFER_EXIT (0x37U)
#define VF_UDS_SID_TESTER_PRESENT (0x3EU)
#define VF_UDS_SID_NEGATIVE_RESPONSE (0x7FU)
#define VF_UDS_POS_RSP_OFFSET (0x40U)
#define VF_UDS_SUPPRESS_POS_RSP_MASK (0x80U)

#define VF_UDS_SESSION_DEFAULT (0x01U)
#define VF_UDS_SESSION_PROGRAMMING (0x02U)
#define VF_UDS_SESSION_EXTENDED (0x03U)

#define VF_UDS_RESET_HARD (0x01U)

#define VF_UDS_SA_REQUEST_SEED (0x01U)
#define VF_UDS_SA_SEND_KEY (0x02U)

#define VF_UDS_AUTH_DEAUTHENTICATE (0x00U)
#define VF_UDS_AUTH_VERIFY_CERT_UNIDIR (0x01U)

#define VF_UDS_RC_START_ROUTINE (0x01U)

/* ========================================================================= */
/* UDS (ISO 14229-1) Negative Response Codes (NRC)                           */
/* ========================================================================= */

#define VF_UDS_NRC_GENERAL_REJECT (0x10U)
#define VF_UDS_NRC_SERVICE_NOT_SUPPORTED (0x11U)
#define VF_UDS_NRC_SUBFUNC_NOT_SUPPORTED (0x12U)
#define VF_UDS_NRC_INCORRECT_MSG_LEN (0x13U)
#define VF_UDS_NRC_CONDITIONS_NOT_CORRECT (0x22U)
#define VF_UDS_NRC_REQUEST_SEQUENCE_ERR (0x24U)
#define VF_UDS_NRC_REQUEST_OUT_OF_RANGE (0x31U)
#define VF_UDS_NRC_SECURITY_ACCESS_DENIED (0x33U)
#define VF_UDS_NRC_INVALID_KEY (0x35U)
#define VF_UDS_NRC_EXCEEDED_ATTEMPTS (0x36U)
#define VF_UDS_NRC_TIME_DELAY_NOT_EXPIRED (0x37U)
#define VF_UDS_NRC_UPLOAD_DOWNLOAD_DENIED (0x70U)
#define VF_UDS_NRC_TRANSFER_DATA_SUSPENDED (0x71U)
#define VF_UDS_NRC_PROGRAMMING_FAILURE (0x72U)
#define VF_UDS_NRC_WRONG_BLOCK_SEQ_COUNTER (0x73U)
#define VF_UDS_NRC_RESPONSE_PENDING (0x78U)
#define VF_UDS_NRC_SUBFUNC_NOT_IN_SESSION (0x7EU)
#define VF_UDS_NRC_SERVICE_NOT_IN_SESSION (0x7FU)

/* ========================================================================= */
/* Project-Defined VinFast PoC OEM Routine IDs (Configurable Defaults)       */
/* NOTE: These RIDs are VinFast PoC defaults, NOT universal ISO values.      */
/* ========================================================================= */

/** @brief PoC RID: verify vehicle safe programming preconditions. */
#define VF_UDS_RID_CHECK_PRECONDITIONS (0x0203U)

/** @brief PoC RID: erase inactive flash bank sector-by-sector. */
#define VF_UDS_RID_ERASE_INACTIVE_BANK (0xFF00U)

/** @brief PoC RID: verify manifest, SHA-256, signature, and anti-rollback. */
#define VF_UDS_RID_VERIFY_IMAGE (0xFF01U)

/** @brief PoC RID: mark verified inactive bank pending for next boot. */
#define VF_UDS_RID_COMMIT_PENDING_SLOT (0xFF02U)

/* ========================================================================= */
/* UDS Timing & Transfer Bounds                                              */
/* ========================================================================= */

/** @brief Standard UDS P2 server response timeout (ms). */
#define VF_UDS_P2_SERVER_MAX_MS (50U)

/** @brief Extended UDS P2* server timeout after NRC 0x78 (ms). */
#define VF_UDS_P2_STAR_SERVER_MAX_MS (5000U)

/** @brief UDS S3 server session inactivity timeout (ms). */
#define VF_UDS_S3_SERVER_MS (5000U)

/** @brief Maximum consecutive invalid SecurityAccess keys before lockout. */
#define VF_UDS_SECURITY_MAX_ATTEMPTS (3U)

/** @brief Penalty delay after exceeding SecurityAccess attempts (ms). */
#define VF_UDS_SECURITY_LOCKOUT_MS (10000U)

/** @brief Maximum firmware payload bytes per UDS 0x36 TransferData block. */
#define VF_UDS_MAX_TRANSFER_DATA_BYTES (1024U)

/** @brief UDS 0x34 maxNumberOfBlockLength = SID(1) + BSC(1) + payload(1024). */
#define VF_UDS_MAX_BLOCK_LENGTH (1026U)

#ifdef __cplusplus
}
#endif

#endif /* VINFAST_OTA_HAL_VF_UDS_CONFIG_H_ */
