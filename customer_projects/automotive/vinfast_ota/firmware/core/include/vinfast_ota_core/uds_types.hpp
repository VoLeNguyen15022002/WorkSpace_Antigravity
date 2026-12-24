/**
 * @file uds_types.hpp
 * @brief Strongly typed UDS, FSM state, telemetry, and manifest codec contracts.
 *
 * Declarations only (Phase 2 Contract-First). Implementations belong to Phase 3.
 */

#ifndef VINFAST_OTA_CORE_UDS_TYPES_HPP_
#define VINFAST_OTA_CORE_UDS_TYPES_HPP_

#include <cstddef>
#include <cstdint>

#include "hal/hal_status.h"
#include "vinfast_ota_hal/vf_hal_campaign_source.h"
#include "vinfast_ota_hal/vf_uds_config.h"

namespace vinfast::ota {

/**
 * @brief Active UDS diagnostic session identifiers (ISO 14229-1).
 */
enum class UdsSession : std::uint8_t {
    kDefault = VF_UDS_SESSION_DEFAULT,
    kProgramming = VF_UDS_SESSION_PROGRAMMING,
    kExtended = VF_UDS_SESSION_EXTENDED
};

/**
 * @brief Canonical UDS negative response codes (ISO 14229-1).
 */
enum class UdsNrc : std::uint8_t {
    kNone = 0x00U,
    kGeneralReject = VF_UDS_NRC_GENERAL_REJECT,
    kServiceNotSupported = VF_UDS_NRC_SERVICE_NOT_SUPPORTED,
    kSubFunctionNotSupported = VF_UDS_NRC_SUBFUNC_NOT_SUPPORTED,
    kIncorrectMessageLength = VF_UDS_NRC_INCORRECT_MSG_LEN,
    kConditionsNotCorrect = VF_UDS_NRC_CONDITIONS_NOT_CORRECT,
    kRequestSequenceError = VF_UDS_NRC_REQUEST_SEQUENCE_ERR,
    kRequestOutOfRange = VF_UDS_NRC_REQUEST_OUT_OF_RANGE,
    kSecurityAccessDenied = VF_UDS_NRC_SECURITY_ACCESS_DENIED,
    kInvalidKey = VF_UDS_NRC_INVALID_KEY,
    kExceededNumberOfAttempts = VF_UDS_NRC_EXCEEDED_ATTEMPTS,
    kRequiredTimeDelayNotExpired = VF_UDS_NRC_TIME_DELAY_NOT_EXPIRED,
    kUploadDownloadNotAccepted = VF_UDS_NRC_UPLOAD_DOWNLOAD_DENIED,
    kTransferDataSuspended = VF_UDS_NRC_TRANSFER_DATA_SUSPENDED,
    kGeneralProgrammingFailure = VF_UDS_NRC_PROGRAMMING_FAILURE,
    kWrongBlockSequenceCounter = VF_UDS_NRC_WRONG_BLOCK_SEQ_COUNTER,
    kResponsePending = VF_UDS_NRC_RESPONSE_PENDING,
    kSubFunctionNotSupportedInActiveSession = VF_UDS_NRC_SUBFUNC_NOT_IN_SESSION,
    kServiceNotSupportedInActiveSession = VF_UDS_NRC_SERVICE_NOT_IN_SESSION
};

/**
 * @brief Target ECU bootloader / UDS reprogramming agent states.
 */
enum class AgentState : std::uint8_t {
    kIdleDefault = 0U,
    kExtendedSession = 1U,
    kProgrammingLocked = 2U,
    kProgrammingUnlocked = 3U,
    kErasedReady = 4U,
    kDownloading = 5U,
    kTransferComplete = 6U,
    kVerifiedPendingCommit = 7U,
    kResetScheduled = 8U,
    kFaultSafeState = 9U
};

/**
 * @brief Vehicle OTA Master campaign orchestrator states.
 */
enum class MasterState : std::uint8_t {
    kIdle = 0U,
    kDiscovering = 1U,
    kRoutingActivating = 2U,
    kCheckingPreconditions = 3U,
    kAuthenticating = 4U,
    kErasingTarget = 5U,
    kRequestingDownload = 6U,
    kTransferringBlocks = 7U,
    kExitingTransfer = 8U,
    kVerifyingAndCommitting = 9U,
    kResettingTarget = 10U,
    kPostBootVerifying = 11U,
    kCompleted = 12U,
    kAbortedSafe = 13U
};

/**
 * @brief Explicit abort reason latched by OtaMaster on campaign failure.
 */
enum class OtaAbortReason : std::uint8_t {
    kNone = 0U,
    kUserAbort = 1U,
    kDiscoveryTimeout = 2U,
    kRoutingDenied = 3U,
    kTlsRequired = 4U,
    kPreconditionUnsafe = 5U,
    kAuthFailed = 6U,
    kEraseFailed = 7U,
    kDownloadRejected = 8U,
    kTransferFailed = 9U,
    kVerifyFailed = 10U,
    kCommitFailed = 11U,
    kPostBootFailed = 12U,
    kTransportError = 13U
};

/**
 * @brief Read-only diagnostic telemetry snapshot for EcuOtaAgent.
 */
struct AgentTelemetry {
    AgentState state{AgentState::kIdleDefault};
    UdsSession session{UdsSession::kDefault};
    UdsNrc last_nrc{UdsNrc::kNone};
    std::uint8_t failed_auth_attempts{0U};
    std::uint8_t next_block_seq{1U};
    bool security_unlocked{false};
    bool routing_activated{false};
    bool post_boot_confirmed{false};
    std::uint32_t expected_image_bytes{0U};
    std::uint32_t bytes_received{0U};
    std::uint64_t lockout_until_ms{0U};
    std::uint64_t last_activity_ms{0U};
};

/**
 * @brief Read-only diagnostic telemetry snapshot for OtaMaster.
 */
struct MasterTelemetry {
    MasterState state{MasterState::kIdle};
    OtaAbortReason abort_reason{OtaAbortReason::kNone};
    UdsNrc last_ecu_nrc{UdsNrc::kNone};
    std::uint8_t next_block_seq{1U};
    std::uint8_t block_retry_count{0U};
    std::uint16_t max_block_length{0U};
    std::uint32_t total_image_bytes{0U};
    std::uint32_t bytes_sent{0U};
    std::uint32_t target_security_version{0U};
};

/**
 * @brief Serializes a signed OTA manifest into a fixed 120-byte big-endian envelope.
 */
[[nodiscard]] hal_status_t serialize_manifest(const vf_ota_manifest_t& manifest,
                                              std::uint8_t* out_buf,
                                              std::size_t buf_cap) noexcept;

/**
 * @brief Validates magic, schema, bounds, and CRC-32 and decodes a manifest envelope.
 */
[[nodiscard]] hal_status_t deserialize_manifest(const std::uint8_t* data,
                                                std::size_t data_len,
                                                vf_ota_manifest_t& out_manifest) noexcept;

}  // namespace vinfast::ota

#endif  // VINFAST_OTA_CORE_UDS_TYPES_HPP_
