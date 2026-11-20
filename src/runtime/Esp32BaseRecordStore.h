#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

class Esp32BaseRecordStore {
public:
    static constexpr size_t MAX_RECORD_TYPE_NAME_LENGTH = 32;
    static constexpr size_t MAX_STORE_PATH_LENGTH = 96;

    enum class StoreState : uint8_t {
        Uninitialized,
        Ready,
        Degraded,
        WriteFault,
        StructuralFault
    };

    enum class StoreError : uint8_t {
        None,
        FileSystemUnavailable,
        InvalidDefinition,
        InsufficientFreeSpace,
        DirectoryCreateFailed,
        FileCreateFailed,
        FileRenameFailed,
        FileSizeMismatch,
        HeaderInvalid,
        DefinitionMismatch,
        TooManySegments,
        SegmentOverlap,
        ReadFailed,
        WriteFailed,
        // Writes are temporarily blocked by OTA maintenance; retryable and
        // never moves the store out of Ready (distinct from WriteFailed).
        WriteSuspended,
        VerifyFailed,
        CleanupFailed,
        InvalidStartTime,
        InvalidPayload,
        IdExhausted,
        RecordsProtected,
        InvalidRelease
    };

    enum class RecordReadResult : uint8_t {
        Found,
        NotFound,
        Corrupt,
        IoError,
        InvalidArgument
    };

    enum class RetentionPolicy : uint8_t {
        RotateOldest,
        PreserveUnreleased
    };

    struct StoreDefinition {
        const char* recordTypeName = nullptr;
        uint16_t storeVersion = 1;
        uint32_t payloadSizeBytes = 0;
        uint32_t maximumStoreBytes = 0;
        uint32_t minimumFileSystemFreeBytes = 0;
        RetentionPolicy retentionPolicy = RetentionPolicy::RotateOldest;
    };

    struct RecordStartTime {
        uint32_t bootId = 0;
        uint32_t uptimeSec = 0;
    };

    struct RecordTiming {
        uint32_t completedEpochSec = 0;
        uint32_t completedBootId = 0;
        uint32_t completedUptimeSec = 0;
        uint32_t durationSec = 0;
    };

    struct RecordView {
        uint32_t recordId = 0;
        RecordTiming timing;
        const uint8_t* payload = nullptr;
        uint32_t payloadSizeBytes = 0;
    };

    struct RecordMetadata {
        uint32_t recordId = 0;
        RecordTiming timing;
    };

    struct StoreStatus {
        StoreState state = StoreState::Uninitialized;
        StoreError error = StoreError::None;
        bool ready = false;
        bool writable = false;
        uint32_t recordCount = 0;
        uint32_t capacity = 0;
        uint32_t damagedRecordCount = 0;
        uint32_t oldestRecordId = 0;
        uint32_t newestRecordId = 0;
        uint32_t nextRecordId = 1;
        uint8_t storageGeneration[16] = {};
        RetentionPolicy retentionPolicy = RetentionPolicy::RotateOldest;
        uint32_t releasedThroughRecordId = 0;
        uint32_t checkpointedReleaseRecordId = 0;
        uint32_t payloadSizeBytes = 0;
        uint32_t slotSizeBytes = 0;
        uint32_t segmentCount = 0;
        uint32_t segmentFileLimitBytes = 0;
        uint32_t currentStoreBytes = 0;
        uint32_t maximumStoreBytes = 0;
        size_t fileSystemTotalBytes = 0;
        size_t fileSystemUsedBytes = 0;
        size_t fileSystemFreeBytes = 0;
        const char* path = nullptr;
        const char* errorReason = nullptr;
    };

    using ReadCallback = void (*)(const RecordView& record, void* user);

    Esp32BaseRecordStore();

    bool begin(const StoreDefinition& definition);
    bool reload();
    bool captureStartTime(RecordStartTime& startTime) const;
    // A failed append may have committed before cleanup failed; reload and inspect
    // the tail before retrying. Protected rotation preserves the last complete fact.
    bool appendPayload(const uint8_t* payload, size_t payloadSizeBytes);
    bool appendInstant(const uint8_t* payload, size_t payloadSizeBytes);
    bool appendCompleted(const RecordStartTime& startTime,
                         const uint8_t* payload,
                         size_t payloadSizeBytes);
    bool appendRecorded(const RecordTiming& timing, const uint8_t* payload, size_t payloadSizeBytes);
    bool readLatest(uint32_t offset,
                    uint32_t limit,
                    uint8_t* scratchBuffer,
                    size_t scratchBufferBytes,
                    ReadCallback callback,
                    void* user = nullptr);
    RecordReadResult readById(uint32_t recordId,
                              uint8_t* payloadOut,
                              size_t payloadOutBytes,
                              RecordMetadata& recordOut);
    // Release is RAM-only and never deletes history. Caller validates consumption.
    bool releaseThrough(uint32_t recordId);
    // Explicit low-frequency persistence; rotation checkpoints before deletion.
    bool checkpointRelease();
    bool clear();
    bool readStatus(StoreStatus& status) const;

    bool isReady() const;
    bool isWritable() const;
    StoreState state() const;
    StoreError lastError() const;
    const char* lastErrorReason() const;
    const char* path() const;

    static bool resolveCompletedEpoch(const RecordTiming& timing, uint32_t& epochSec);
    static bool resolveStartedEpoch(const RecordTiming& timing, uint32_t& epochSec);
    static const char* storeStateName(StoreState state);
    static const char* storeErrorName(StoreError error);

private:
    friend class Esp32BaseStorage;

    static constexpr size_t MAX_RUNTIME_SEGMENTS = 40;

    struct SegmentRuntime {
        uint32_t firstRecordId = 0;
        uint32_t fileBytes = 0;
        uint32_t fileLimitBytes = 0;
        uint32_t candidateSlots = 0;
        uint32_t fullSlots = 0;
        uint32_t validCount = 0;
        uint32_t damagedCount = 0;
        uint32_t oldestValidId = 0;
        uint32_t newestValidId = 0;
        bool headerValid = false;
        bool sealed = true;
    };

    bool loadOrCreate();
    bool loadExisting();
    bool createNew();
    bool scanSegments();
    bool scanOneSegment(SegmentRuntime& segment);
    bool appendWithDuration(uint32_t durationSec, const uint8_t* payload, size_t payloadSizeBytes);
    bool appendToExistingSegment(SegmentRuntime& segment,
                                 const uint8_t* metadata,
                                 const uint8_t* payload,
                                 const uint8_t* crcBytes);
    bool createSegmentWithRecord(const uint8_t* metadata,
                                 const uint8_t* payload,
                                 const uint8_t* crcBytes);
    bool removeOldestSegment();
    bool ensureBudgetForAppend(bool& appendExisting);
    bool writeControlHeader(uint8_t copyIndex,
                            uint32_t firstVisibleId,
                            uint32_t nextRecordIdHint,
                            uint32_t sequence);
    void recalculateRuntimeCounts();
    void setError(StoreError error, StoreState state);
    void resetRuntime();

    char recordTypeName_[MAX_RECORD_TYPE_NAME_LENGTH + 1];
    char path_[MAX_STORE_PATH_LENGTH];
    char controlPath_[MAX_STORE_PATH_LENGTH];
    char tempPath_[MAX_STORE_PATH_LENGTH];
    uint16_t storeVersion_;
    uint32_t payloadSizeBytes_;
    uint32_t maximumStoreBytes_;
    uint32_t minimumFileSystemFreeBytes_;
    uint32_t slotSizeBytes_;
    uint32_t capacity_;
    uint32_t segmentFileLimitBytes_;
    uint32_t currentStoreBytes_;
    uint32_t firstVisibleId_;
    uint32_t controlNextRecordId_;
    uint32_t headerSequence_;
    uint8_t activeHeader_;
    uint8_t storageGeneration_[16];
    RetentionPolicy retentionPolicy_;
    uint32_t releasedThroughRecordId_;
    uint32_t checkpointedReleaseRecordId_;
    uint32_t recordCount_;
    uint32_t damagedRecordCount_;
    uint32_t oldestRecordId_;
    uint32_t newestRecordId_;
    uint32_t nextRecordId_;
    SegmentRuntime segments_[MAX_RUNTIME_SEGMENTS];
    uint8_t segmentCount_;
    StoreState state_;
    StoreError error_;
    bool definitionSet_;
};
