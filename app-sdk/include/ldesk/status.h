/**
 * @file    status.h
 * @brief   Shared status/error codes for ldesk public APIs
 *
 * Convention:
 *   LDESK_OK is zero; every error is a positive, stable enum value.
 *   APIs that return a value (for example brightness percent) keep the
 *   value on success and return a negative value on failure; APIs that only
 *   report success/failure return ldesk_status_t directly.
 */
#ifndef LDESK_STATUS_H
#define LDESK_STATUS_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ldesk_status
{
    LDESK_OK = 0,
    LDESK_ERR_ARGUMENT = 1,  /**< invalid argument / null pointer / range */
    LDESK_ERR_IO = 2,        /**< open/read/write/path failure */
    LDESK_ERR_DECODE = 3,    /**< data decoded but invalid/corrupt */
    LDESK_ERR_UNSUPPORTED = 4, /**< format/operation not supported */
    LDESK_ERR_NOMEM = 5,     /**< allocation failed */
    LDESK_ERR_BUSY = 6,      /**< resource busy / operation in progress */
    LDESK_ERR_TIMEOUT = 7,   /**< timed out */
    LDESK_ERR_PERMISSION = 8,/**< permission denied */
    LDESK_ERR_STATE = 9,     /**< wrong state for this operation */
    LDESK_ERR_INTERNAL = 10, /**< unexpected internal failure */
} ldesk_status_t;

/** Stable lowercase name for logs and app UI mapping. */
const char *ldesk_status_name(ldesk_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* LDESK_STATUS_H */
