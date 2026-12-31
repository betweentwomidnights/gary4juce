/* libdettato V1: a stable C ABI for embedding dettato.cpp (audio to MIDI notes on ggml).
 *
 * The same contract as stems.cpp's libstems V1, so a host that embeds one can embed the other:
 *
 *   dettato_get_api(DETTATO_ABI_VERSION_1) -> context_create -> request_init -> transcribe
 *                                          -> use result.notes -> result_free -> context_destroy
 *
 * Every public struct but the elements of result.notes and result.tracks is size tagged: zero it, set
 * `size = sizeof(struct)`, then call its initializer from the table, which writes the defaults. Structs may grow by
 * appending fields in a later revision of V1; the library validates against the frozen *_MIN_SIZE values below, never
 * against a future sizeof. dettato_note_v1 and dettato_track_v1 are frozen for V1.
 *
 * All text is UTF-8, paths included.
 *
 * Threading: a context is not reentrant. Use one context per thread, or serialise calls. transcribe() blocks for
 * seconds to minutes, so call it from a worker thread.
 */
#ifndef LIBDETTATO_V1_H
#define LIBDETTATO_V1_H

#include <stddef.h>
#include <stdint.h>

#ifndef DETTATO_API
#  if defined(_WIN32) && defined(DETTATO_BUILD_DLL)
#    define DETTATO_API __declspec(dllexport)
#  elif defined(__GNUC__) && defined(DETTATO_BUILD_DLL)
#    define DETTATO_API __attribute__((visibility("default")))
#  else
#    define DETTATO_API
#  endif
#endif

#if defined(_WIN32)
#  define DETTATO_CALL __cdecl
#else
#  define DETTATO_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dettato_context dettato_context;

#define DETTATO_ABI_VERSION_1 1u

typedef int32_t dettato_status_v1;
enum {
    DETTATO_STATUS_OK_V1                 = 0,
    DETTATO_STATUS_INVALID_ARGUMENT_V1   = 1,
    DETTATO_STATUS_UNSUPPORTED_ABI_V1    = 2,
    DETTATO_STATUS_CANCELLED_V1          = 3,
    DETTATO_STATUS_MODEL_ERROR_V1        = 4,   /* not a dettato GGUF, or one of another format version */
    DETTATO_STATUS_IO_ERROR_V1           = 5,   /* no file at model_path */
    DETTATO_STATUS_OUT_OF_MEMORY_V1      = 6,   /* the device's memory or the host's */
    DETTATO_STATUS_INTERNAL_ERROR_V1     = 7,
    DETTATO_STATUS_DEVICE_UNAVAILABLE_V1 = 8    /* no such device, or it cannot start or run the networks */
};

typedef struct {
    uint32_t size;
    dettato_status_v1 code;
    char message[1024];
} dettato_error_v1;

typedef int32_t dettato_device_type_v1;
enum {
    DETTATO_DEVICE_CPU_V1            = 0,
    DETTATO_DEVICE_GPU_V1            = 1,   /* a discrete GPU, or Apple's */
    DETTATO_DEVICE_INTEGRATED_GPU_V1 = 2
};

/* Strings stay valid until the library is unloaded. */
typedef struct {
    uint32_t size;
    dettato_device_type_v1 type;
    const char* id;             /* for context_config.device: "Vulkan1", "MTL0", "CPU" */
    const char* name;           /* "NVIDIA GeForce RTX 5070 Laptop GPU" */
    const char* backend;        /* "Vulkan", "Metal" or "CPU" */
    uint64_t memory_total;      /* bytes; 0 when unknown */
    int32_t is_default;         /* the device context_create tries first when none is named */
    uint32_t reserved;
} dettato_device_v1;

typedef struct {
    uint32_t size;
    const char* model_path;     /* dettato-f16.gguf */
    /* NULL or "" = the first discrete GPU, or the CPU when there is none or it cannot run the networks. An integrated
     * GPU, which can be slower than the CPU, is only used when named. A device named here (an id from device_info, in
     * any case, so "cpu" too) is never swapped for another: it loads there or fails. */
    const char* device;
    int32_t cpu_threads;        /* 0 = the performance cores on a Mac, half the logical CPUs elsewhere */
} dettato_context_config_v1;

/* Borrowed from the context: strings stay valid until context_destroy. */
typedef struct {
    uint32_t size;
    dettato_device_type_v1 device_type;
    const char* device_id;
    const char* device_name;
    const char* backend;
    const char* fallback_reason; /* why the default GPU was passed over for the CPU; empty when it was not */
} dettato_context_info_v1;

typedef int32_t dettato_stage_v1;
enum {
    DETTATO_STAGE_TRANSCRIBING_V1 = 0,
    DETTATO_STAGE_REPAIRING_V1    = 1,
    DETTATO_STAGE_GROUPING_V1     = 2,   /* into instrument tracks */
    DETTATO_STAGE_DRUMS_V1        = 3
};

typedef struct {
    uint32_t size;
    dettato_stage_v1 stage;
    float stage_fraction;       /* 0..1 within the stage */
    float fraction;             /* 0..1 over the whole call; never goes back */
} dettato_progress_v1;

/* Called on the thread that called transcribe(). */
typedef void (DETTATO_CALL *dettato_progress_callback_v1)(void* user, const dettato_progress_v1* progress);
/* Return non-zero to cancel; transcribe() then returns DETTATO_STATUS_CANCELLED_V1. Polled often, so only read a flag.
 * It can be called from a second thread, never from two at once. */
typedef int32_t (DETTATO_CALL *dettato_cancel_callback_v1)(void* user);
typedef void (DETTATO_CALL *dettato_reserved_function_v1)(void);

typedef struct {
    uint32_t size;
    int32_t pitched;            /* default 1: the pitched notes, in their instrument tracks */
    int32_t drums;              /* default 1: the drum track. Needs a sample_rate of 40000 or more; without it there is
                                   no drum track and no error */
    int32_t bass_line;          /* default 0. 1: the recording is one bass part, such as a separated stem. The pitched
                                   notes come back as one "electric bass" track, one note at a time; it is faster, and
                                   gets more octaves right */
    int32_t corrections;        /* default 1: write one stroke on a drum kit as one hit. 0: the hits as upstream
                                   dettato.cpp writes them */
    uint32_t reserved;
    const float* samples;       /* mono; not finite is read as silence */
    uint64_t n_samples;
    double sample_rate;         /* 16000 or more: pass the recording's own rate, not a resampled one */
    dettato_progress_callback_v1 on_progress;
    dettato_cancel_callback_v1 should_cancel;
    void* callback_user;
} dettato_request_v1;

typedef struct {
    double onset;               /* seconds from the first sample */
    double offset;
    int32_t pitch;              /* MIDI note; the General MIDI percussion key on a drum track */
    int32_t velocity;           /* 1..127. For pitched notes this is dettato's confidence: it does not hear loudness */
    int32_t track;              /* index into result.tracks */
    int32_t reserved;
} dettato_note_v1;

typedef struct {
    const char* name;           /* "acoustic piano", "alto sax", "drums" */
    int32_t program;            /* General MIDI program, 0..127; unused for drums */
    int32_t is_drum;
} dettato_track_v1;

/* Library-owned. result_free releases it, and is safe on a zeroed or freed result. No notes is not an error. */
typedef struct {
    uint32_t size;
    uint32_t n_tracks;
    uint64_t n_notes;
    const dettato_note_v1* notes;   /* sorted by onset, then track, then pitch */
    const dettato_track_v1* tracks; /* pitched tracks largest first, then the drum track if any */
    double seconds;                 /* the length of the input */
    double tuning_cents;            /* how far the recording is from A440; the pitches are the nearest in its tuning */
    const char* drum_model;         /* "drum-kit", "orchestral", or "" when the drums did not run */
    void* owner;                    /* the library's own */
} dettato_result_v1;

typedef struct dettato_api_v1 {
    uint32_t size;
    uint32_t abi_version;
    const char* (DETTATO_CALL *runtime_version)(void);

    void (DETTATO_CALL *error_init)(dettato_error_v1* error);
    void (DETTATO_CALL *device_init)(dettato_device_v1* device);
    void (DETTATO_CALL *context_config_init)(dettato_context_config_v1* config);
    void (DETTATO_CALL *context_info_init)(dettato_context_info_v1* info);
    void (DETTATO_CALL *request_init)(dettato_request_v1* request);
    void (DETTATO_CALL *result_init)(dettato_result_v1* result);

    /* The devices are listed once per process, which can take a second. There is always a CPU, and it is the last. */
    uint32_t (DETTATO_CALL *device_count)(void);
    dettato_status_v1 (DETTATO_CALL *device_info)(uint32_t index,
                                                  dettato_device_v1* device,
                                                  dettato_error_v1* error);

    dettato_status_v1 (DETTATO_CALL *context_create)(const dettato_context_config_v1* config,
                                                     dettato_context** out_context,
                                                     dettato_error_v1* error);
    void (DETTATO_CALL *context_destroy)(dettato_context* context);
    dettato_status_v1 (DETTATO_CALL *context_info)(dettato_context* context,
                                                   dettato_context_info_v1* info,
                                                   dettato_error_v1* error);
    /* The context can be used again after any error. result is only written on success. */
    dettato_status_v1 (DETTATO_CALL *transcribe)(dettato_context* context,
                                                 const dettato_request_v1* request,
                                                 dettato_result_v1* result,
                                                 dettato_error_v1* error);
    void (DETTATO_CALL *result_free)(dettato_result_v1* result);

    dettato_reserved_function_v1 reserved[16];
} dettato_api_v1;

/* Frozen V1 prefixes: each names the last field of the initial V1 contract. */
#define DETTATO_FIELD_END_(type, field) \
    ((uint32_t)(offsetof(type, field) + sizeof(((type*)0)->field)))
#define DETTATO_ERROR_V1_MIN_SIZE          DETTATO_FIELD_END_(dettato_error_v1, message)
#define DETTATO_DEVICE_V1_MIN_SIZE         DETTATO_FIELD_END_(dettato_device_v1, reserved)
#define DETTATO_CONTEXT_CONFIG_V1_MIN_SIZE DETTATO_FIELD_END_(dettato_context_config_v1, cpu_threads)
#define DETTATO_CONTEXT_INFO_V1_MIN_SIZE   DETTATO_FIELD_END_(dettato_context_info_v1, fallback_reason)
#define DETTATO_PROGRESS_V1_MIN_SIZE       DETTATO_FIELD_END_(dettato_progress_v1, fraction)
#define DETTATO_REQUEST_V1_MIN_SIZE        DETTATO_FIELD_END_(dettato_request_v1, callback_user)
#define DETTATO_RESULT_V1_MIN_SIZE         DETTATO_FIELD_END_(dettato_result_v1, owner)
#define DETTATO_API_V1_MIN_SIZE            DETTATO_FIELD_END_(dettato_api_v1, result_free)

/* The only symbol a dynamically loaded consumer needs to resolve. NULL for an unsupported ABI
 * major. The table is static and owned by the library for the lifetime of the module. */
DETTATO_API const dettato_api_v1* DETTATO_CALL dettato_get_api(uint32_t abi_version);

#ifdef __cplusplus
}
#endif

#endif /* LIBDETTATO_V1_H */
