#ifndef ZBVALIDATERESPONSE_H
#define ZBVALIDATERESPONSE_H

#include <stdbool.h>

#include <json.h>

/** One detected service: name, key and category, all strings. */
typedef struct {
    char* name;
    char* key;
    char* category;
} ZBDetectedService;

typedef struct {
    ZBDetectedService* data;
    int size;
} ZBDetectedServiceVector;

/** The domain_detected_services object of a validate result. */
typedef struct {
    ZBDetectedServiceVector integrations;
    ZBDetectedServiceVector services;
} ZBDomainDetectedServices;

/** Parses the object (strict: wrong types report a shape error). NULL for a non-object. Free with zb_domain_detected_services_free. */
ZBDomainDetectedServices* zb_domain_detected_services_from_json(const json_object* j);

/** Deep copy; NULL in, NULL out. */
ZBDomainDetectedServices* zb_domain_detected_services_copy(const ZBDomainDetectedServices* instance);

/** Frees the object and its lists. NULL-safe. */
void zb_domain_detected_services_free(ZBDomainDetectedServices* instance);

/** 1 if equal (both NULL counts as equal), 0 otherwise. */
int zb_domain_detected_services_compare(const ZBDomainDetectedServices* a, const ZBDomainDetectedServices* b);

/** Heap string, or NULL on allocation failure. NULL instance gives "null". */
char* zb_domain_detected_services_to_string(const ZBDomainDetectedServices* instance);

/**
 * Enum that lists all the possible statuses of the email validation result.
 */
typedef enum {
    UnknownValue,
    Valid,
    Invalid,
    CatchAll,
    Spamtrap,
    Abuse,
    DoNotMail
} ZBValidateStatus;

/**
 * @brief Function used to return ZBValidateStatus corresponding to a string.
 *
 * @param string status string
 * @return ZBValidateStatus corresponding status
 */
ZBValidateStatus status_from_string(const char* string);


/**
 * Enum that lists all the possible sub-statuses of the email validation result.
 */
typedef enum {
    None,
    AntispamSystem,
    Greylisted,
    MailServerTemporaryError,
    ForcibleDisconnect,
    MailServerDidNotRespond,
    TimeoutExceeded,
    FailedSmtpConnection,
    MailboxQuotaExceeded,
    ExceptionOccurred,
    PossibleTrap,
    RoleBased,
    GlobalSuppression,
    MailboxNotFound,
    NoDnsEntries,
    FailedSyntaxCheck,
    PossibleTypo,
    UnroutableIpAddress,
    LeadingPeriodRemoved,
    DoesNotAcceptMail,
    AliasAddress,
    RoleBasedCatchAll,
    Disposable,
    Toxic,
    AcceptAll,
    AiAgentMailbox
} ZBValidateSubStatus;

/**
 * @brief Function used to return ZBValidateSubStatus corresponding to a string.
 *
 * @param string status string
 * @return ZBValidateSubStatus corresponding substatus
 */
ZBValidateSubStatus sub_status_from_string(const char* string);


/**
 * @brief The struct associated with the GET /validate request.
 *
 */
typedef struct {
    char* address;
    ZBValidateStatus status;
    ZBValidateSubStatus sub_status;
    char* account;
    char* domain;
    char* did_you_mean;
    char* domain_age_days;
    char* active_in_days;
    char* active_first_seen;
    bool free_email;
    bool mx_found;
    char* mx_record;
    char* smtp_provider;
    bool catchall_domain;
    bool catchall_domain_set;
    char* first_name;
    char* last_name;
    char* gender;
    char* city;
    char* region;
    char* zip_code;
    char* country;
    char* processed_at;
    char* error;
    /*
     * Appended rather than grouped with the fields above, so the members
     * before them keep their offsets.
     */
    /** Returned with domain_info set to true. */
    char* domain_website_exists;
    /** Returned with domain_info set to true. */
    char* domain_registrant_company_name;
    /**
     * Set instead of a result while a greylist_processing retry is still
     * running. The API spells this key "Message".
     */
    char* message;
    /**
     * Returned with domain_info set to true (and await_domain_info for the
     * full answer). NULL when the key is absent or null; a null list inside
     * it reads as empty. Owned by the response; zb_validate_response_free
     * frees it.
     */
    ZBDomainDetectedServices* domain_detected_services;
} ZBValidateResponse;

/**
 * @brief Function used to initialize a new ZBValidateResponse.
 *
 * @return ZBValidateResponse new instance
 */
ZBValidateResponse new_zb_validate_response(void);

/**
 * @brief Function used to serialize a ZBValidateResponse.
 *
 * @param response ZBValidateResponse pointer
 * @return char* serialization
 */
char* zb_validate_response_to_string(ZBValidateResponse* response);

/**
 * @brief Function used to create ZBValidateResponse from a json object.
 *
 * @param j json pointer
 * @return ZBValidateResponse new instance
 */
ZBValidateResponse zb_validate_response_from_json(const json_object* j);

/**
 * @brief Function used to compare ZBValidateResponse instances.
 *
 * @param response1 ZBValidateResponse pointer
 * @param response2 ZBValidateResponse pointer
 * @return int 1 if the instances are equal, 0 otherwise
 */
int compare_zb_validate_response(const ZBValidateResponse* response1, const ZBValidateResponse* response2);

/**
 * @brief Frees the strings of a ZBValidateResponse the SDK produced (every string field is a
 * heap copy owned by the caller), sets them to NULL. NULL-safe and idempotent.
 *
 * @param instance ZBValidateResponse pointer
 */
void zb_validate_response_free(ZBValidateResponse* instance);

#endif