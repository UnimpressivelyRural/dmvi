#pragma once
#define VISE_NATIVE_TRACER_API_VERSION 1u

enum vise_native_trace_source {
    VISE_NATIVE_TRACE_GAME_SCRIPT = 1,
    VISE_NATIVE_TRACE_VISE_MOD = 2
};

enum vise_native_trace_format {
    VISE_NATIVE_TRACE_LOG = 0,
    VISE_NATIVE_TRACE_JSONL = 1
};

typedef struct vise_native_trace_event_v1 {
    uint64_t seq, timestamp_us, hash;
    uint32_t source, arg_count;
    uint64_t args[4], result;
    uint32_t is_unnamed;
    char name[96];
} vise_native_trace_event_v1;

typedef struct vise_native_trace_summary_v1 {
    uint64_t hash, hit_count;
    uint32_t arg_count, is_unnamed;
    uint64_t last_args[4], last_result;
    char name[96];
} vise_native_trace_summary_v1;

typedef struct vise_native_trace_stats_v1 {
    uint64_t total_hits, unique_hashes, recorded_events, retained_events;
    uint32_t enabled, game_hook_active;
} vise_native_trace_stats_v1;

typedef struct vise_native_tracer_api_v1 {
    uint32_t size, version;
    void* ctx;
    uint32_t (VISE_CALL *is_enabled)(void*);
    void (VISE_CALL *set_enabled)(void*, uint32_t);
    void (VISE_CALL *set_flags)(void*, uint32_t unnamed_only, uint32_t trace_game,
                                uint32_t trace_mods, uint32_t deduplicate_ms);
    vise_status_t (VISE_CALL *add_allow)(void*, uint64_t);
    vise_status_t (VISE_CALL *add_block)(void*, uint64_t);
    void (VISE_CALL *clear_filters)(void*);
    void (VISE_CALL *clear_records)(void*);
    void (VISE_CALL *stats)(void*, vise_native_trace_stats_v1*);
    uint32_t (VISE_CALL *snapshot_recent)(void*, vise_native_trace_event_v1*, uint32_t);
    uint32_t (VISE_CALL *snapshot_summary)(void*, vise_native_trace_summary_v1*, uint32_t);
    vise_status_t (VISE_CALL *dump_to_file)(void*, const char* utf8_path, uint32_t format);
    /* Reads hash, source, arg_count, args and result only. */
    void (VISE_CALL *record_event)(void*, const vise_native_trace_event_v1*);
} vise_native_tracer_api_v1;

