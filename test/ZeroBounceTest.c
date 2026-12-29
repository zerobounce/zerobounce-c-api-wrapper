#include <curl/curl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "unity.h"
#include "fff.h"

#include "ZeroBounce/ZeroBounce.h"
#include "ZeroBounce/zb_internal.h"

void offline_run_tests(void);
void warmup_run_tests(void);

DEFINE_FFF_GLOBALS;

/*
 * Where the download tests write, as an absolute path derived from this
 * source file, so the suite passes from any working directory. The directory
 * is made when missing; the result ends in name and is valid until the sixteen
 * calls after it.
 */
char *zb_test_dl(const char *name) {
    static char ring[16][1024];
    static unsigned next;
    char *out = ring[next++ % 16];
    const char *file = __FILE__;
    const char *slash = strrchr(file, '/');
    size_t dir_len = slash ? (size_t)(slash - file) : 0;
    char dir[1024];
    int dir_written = snprintf(dir, sizeof(dir), "%.*s%sdownloads", (int)dir_len, slash ? file : "", slash ? "/" : "");
    int out_written;
    TEST_ASSERT_TRUE_MESSAGE(dir_written >= 0 && (size_t)dir_written < sizeof(dir),
        "the downloads directory path was truncated");
    mkdir(dir, 0777);
    out_written = snprintf(out, sizeof(ring[0]), "%s/%s", dir, name);
    TEST_ASSERT_TRUE_MESSAGE(out_written >= 0 && (size_t)out_written < sizeof(ring[0]),
        "a download path was truncated");
    return out;
}

static ZeroBounce* zb;
static ZBErrorResponse expected_error_response;
static ZBCreditsResponse expected_credits_response;
static ZBGetApiUsageResponse expected_api_usage_response;
static ZBValidateResponse expected_validate_response;
static ZBValidateBatchResponse expected_validate_batch_response;
static ZBSendFileResponse expected_send_file_response;
static ZBFileStatusResponse expected_file_status_response;
static ZBGetFileResponse expected_get_file_response;
static ZBDeleteFileResponse expected_delete_file_response;
static ZBActivityDataResponse expected_activity_data_response;
static ZBScoreEmailResponse expected_score_email_response;
static ZBFindEmailResponse expected_find_email_response;
static ZBDomainSearchResponse expected_domain_search_response;

static char* response_json = "";
static const char* mock_content_type = "application/json";

void on_error_valid(ZBErrorResponse error_response) {
    TEST_FAIL_MESSAGE(zb_error_response_to_string(&error_response));
}

void on_error_invalid(ZBErrorResponse error_response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_error_response(&expected_error_response, &error_response));
    zb_error_response_free(&error_response);
}

void on_success_credits_valid(ZBCreditsResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_credits_response(&expected_credits_response, &response));
}

void on_success_credits_invalid(ZBCreditsResponse response) {
    TEST_FAIL_MESSAGE(zb_credits_response_to_string(&response));
}

void on_success_api_usage_valid(ZBGetApiUsageResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_get_api_usage_response(&expected_api_usage_response, &response));
    zb_get_api_usage_response_free(&response);
}

void on_success_api_usage_invalid(ZBGetApiUsageResponse response) {
    TEST_FAIL_MESSAGE(zb_get_api_usage_response_to_string(&response));
}

void on_success_validate_valid(ZBValidateResponse response) {
    TEST_ASSERT_EQUAL_INT(1,compare_zb_validate_response(&expected_validate_response, &response));
    zb_validate_response_free(&response);
}

void on_success_validate_invalid(ZBValidateResponse response) {
    TEST_FAIL_MESSAGE(zb_validate_response_to_string(&response));
}

void on_success_validate_batch_valid(ZBValidateBatchResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_validate_batch_response(&expected_validate_batch_response, &response));
    zb_validate_batch_response_free(&response);
}

void on_success_validate_batch_invalid(ZBValidateBatchResponse response) {
    TEST_FAIL_MESSAGE(zb_validate_batch_response_to_string(&response));
}

void on_success_send_file_valid(ZBSendFileResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_send_file_response(&expected_send_file_response, &response));
    zb_send_file_response_free(&response);
}

void on_success_send_file_invalid(ZBSendFileResponse response) {
    TEST_FAIL_MESSAGE(zb_send_file_response_to_string(&response));
}

void on_success_file_status_valid(ZBFileStatusResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_file_status_response(&expected_file_status_response, &response));
    zb_file_status_response_free(&response);
}

void on_success_file_status_invalid(ZBFileStatusResponse response) {
    TEST_FAIL_MESSAGE(zb_file_status_response_to_string(&response));
}

void on_success_get_file_valid(ZBGetFileResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_get_file_response(&expected_get_file_response, &response));
    zb_get_file_response_free(&response);
}

void on_success_get_file_invalid(ZBGetFileResponse response) {
    TEST_FAIL_MESSAGE(zb_get_file_response_to_string(&response));
}

void on_success_delete_file_valid(ZBDeleteFileResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_delete_file_response(&expected_delete_file_response, &response));
    zb_delete_file_response_free(&response);
}

void on_success_delete_file_invalid(ZBDeleteFileResponse response) {
    TEST_FAIL_MESSAGE(zb_delete_file_response_to_string(&response));
}

void on_success_activity_data_valid(ZBActivityDataResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_activity_data_response(&expected_activity_data_response, &response));
    zb_activity_data_response_free(&response);
}

void on_success_activity_data_invalid(ZBActivityDataResponse response) {
    TEST_FAIL_MESSAGE(zb_activity_data_response_to_string(&response));
}

void on_success_score_email_valid(ZBScoreEmailResponse response) {
    TEST_ASSERT_EQUAL_INT(1, compare_zb_score_email_response(&expected_score_email_response, &response));
    zb_score_email_response_free(&response);
}

static char last_raw_json_buffer[4096];
static const char *last_raw_json_response = NULL;

void on_success_raw_json(const char *json_response) {
    if (!json_response) {
        last_raw_json_buffer[0] = '\0';
    } else {
        strncpy(last_raw_json_buffer, json_response, sizeof(last_raw_json_buffer) - 1);
        last_raw_json_buffer[sizeof(last_raw_json_buffer) - 1] = '\0';
    }
    last_raw_json_response = last_raw_json_buffer;
}

void on_success_score_email_invalid(ZBScoreEmailResponse response) {
    TEST_FAIL_MESSAGE(zb_score_email_response_to_string(&response));
}

void on_success_find_email_valid(ZBFindEmailResponse response) {
    TEST_ASSERT_TRUE(
        zb_find_email_response_compare(&expected_find_email_response, &response)
    );
}

void on_success_search_domain_valid(ZBDomainSearchResponse response) {
    TEST_ASSERT_TRUE(
        zb_domain_search_response_compare(&expected_domain_search_response, &response)
    );
}

// Handle mocks

void mock_set_write_callback(CURL* curl, memory* response_data) {
    size_t real_size = strlen(response_json);
    response_data->response = (char*)malloc(real_size + 1);
    strcpy(response_data->response, response_json);
    response_data->size = real_size;
}

FAKE_VALUE_FUNC(CURLcode, curl_easy_perform, CURL*);
FAKE_VOID_FUNC(set_write_callback, CURL*, memory*);
FAKE_VALUE_FUNC(long, get_http_code, CURL*);
FAKE_VALUE_FUNC(char*, get_content_type_value, CURL*);

static int mock_http_perform(memory* response_data, long* http_code, char** content_type_out) {
    size_t len = strlen(response_json);
    response_data->response = (char*)malloc(len + 1);
    if (!response_data->response) return 0;
    memcpy(response_data->response, response_json, len + 1);
    response_data->size = len;
    *http_code = (long)get_http_code_fake.return_val;
    if (content_type_out)
        *content_type_out = mock_content_type ? strdup(mock_content_type) : NULL;
    return 1;
}

// Tests

void setUp(void) {
    zb = zero_bounce_get_instance();
    zero_bounce_initialize(zb, "api_key");

    zero_bounce_set_http_perform_for_test(mock_http_perform);
    mock_content_type = "application/json";

    RESET_FAKE(curl_easy_perform);
    RESET_FAKE(set_write_callback);
    RESET_FAKE(get_http_code);
    RESET_FAKE(get_content_type_value);

    curl_easy_perform_fake.return_val = CURLE_OK;
    set_write_callback_fake.custom_fake = mock_set_write_callback;
}

void tearDown(void) {
}

void test_get_credits_invalid(void)
{
    response_json = "{\"Credits\":\"-1\"}";

    get_http_code_fake.return_val = 400;

    expected_error_response = parse_error(response_json);
    get_credits(zb, on_success_credits_invalid, on_error_invalid);
}

void test_get_credits_valid(void)
{
    response_json = "{\"Credits\":\"100\"}";

    get_http_code_fake.return_val = 200;

    expected_credits_response = zb_credits_response_from_json(json_tokener_parse(response_json));
    get_credits(zb, on_success_credits_valid, on_error_valid);
}

void test_get_api_usage_invalid(void)
{
    response_json = "{\"error\":\"Invalid API key\"}";

    get_http_code_fake.return_val = 400;

    expected_error_response = parse_error(response_json);

    struct tm start_date;
    start_date.tm_year = 118;
    start_date.tm_mon = 0;
    start_date.tm_mday = 1;

    struct tm end_date;
    end_date.tm_year = 123;
    end_date.tm_mon = 11;
    end_date.tm_mday = 12;

    get_api_usage(zb, start_date, end_date, on_success_api_usage_invalid, on_error_invalid);
}

void test_get_api_usage_valid(void)
{
    response_json =  "{\n"
        "    \"total\": 3,\n"
        "    \"status_valid\": 1,\n"
        "    \"status_invalid\": 2,\n"
        "    \"status_catch_all\": 0,\n"
        "    \"status_do_not_mail\": 0,\n"
        "    \"status_spamtrap\": 0,\n"
        "    \"status_unknown\": 0,\n"
        "    \"sub_status_toxic\": 0,\n"
        "    \"sub_status_disposable\": 0,\n"
        "    \"sub_status_role_based\": 0,\n"
        "    \"sub_status_possible_trap\": 0,\n"
        "    \"sub_status_global_suppression\": 0,\n"
        "    \"sub_status_timeout_exceeded\": 0,\n"
        "    \"sub_status_mail_server_temporary_error\": 0,\n"
        "    \"sub_status_mail_server_did_not_respond\": 0,\n"
        "    \"sub_status_greylisted\": 0,\n"
        "    \"sub_status_antispam_system\": 0,\n"
        "    \"sub_status_does_not_accept_mail\": 0,\n"
        "    \"sub_status_exception_occurred\": 0,\n"
        "    \"sub_status_failed_syntax_check\": 0,\n"
        "    \"sub_status_mailbox_not_found\": 2,\n"
        "    \"sub_status_unroutable_ip_address\": 0,\n"
        "    \"sub_status_possible_typo\": 0,\n"
        "    \"sub_status_no_dns_entries\": 0,\n"
        "    \"sub_status_role_based_catch_all\": 0,\n"
        "    \"sub_status_mailbox_quota_exceeded\": 0,\n"
        "    \"sub_status_forcible_disconnect\": 0,\n"
        "    \"sub_status_failed_smtp_connection\": 0,\n"
        "    \"sub_status_mx_forward\": 0,\n"
        "    \"sub_status_alternate\": 0,\n"
        "    \"sub_status_blocked\": 0,\n"
        "    \"sub_status_allowed\": 0,\n"
        "    \"sub_status_accept_all\": 0,\n"
        "    \"sub_status_gold\": 0,\n"
        "    \"sub_status_role_based_accept_all\": 0,\n"
        "    \"start_date\": \"1/1/2018\",\n"
        "    \"end_date\": \"12/12/2019\"\n"
        "}";

    get_http_code_fake.return_val = 200;

    expected_api_usage_response = zb_get_api_usage_response_from_json(json_tokener_parse(response_json));

    struct tm start_date;
    start_date.tm_year = 118;
    start_date.tm_mon = 0;
    start_date.tm_mday = 1;

    struct tm end_date;
    end_date.tm_year = 123;
    end_date.tm_mon = 11;
    end_date.tm_mday = 12;

    get_api_usage(zb, start_date, end_date, on_success_api_usage_valid, on_error_valid);
}

void test_get_api_usage_response_parse_and_compare(void)
{
    const char* json = "{\n"
        "    \"total\": 3,\n"
        "    \"status_valid\": 1,\n"
        "    \"status_invalid\": 2,\n"
        "    \"status_catch_all\": 0,\n"
        "    \"status_do_not_mail\": 0,\n"
        "    \"status_spamtrap\": 0,\n"
        "    \"status_unknown\": 0,\n"
        "    \"sub_status_toxic\": 0,\n"
        "    \"sub_status_disposable\": 0,\n"
        "    \"sub_status_role_based\": 0,\n"
        "    \"sub_status_possible_trap\": 0,\n"
        "    \"sub_status_global_suppression\": 0,\n"
        "    \"sub_status_timeout_exceeded\": 0,\n"
        "    \"sub_status_mail_server_temporary_error\": 0,\n"
        "    \"sub_status_mail_server_did_not_respond\": 0,\n"
        "    \"sub_status_greylisted\": 0,\n"
        "    \"sub_status_antispam_system\": 0,\n"
        "    \"sub_status_does_not_accept_mail\": 0,\n"
        "    \"sub_status_exception_occurred\": 0,\n"
        "    \"sub_status_failed_syntax_check\": 0,\n"
        "    \"sub_status_mailbox_not_found\": 2,\n"
        "    \"sub_status_unroutable_ip_address\": 0,\n"
        "    \"sub_status_possible_typo\": 0,\n"
        "    \"sub_status_no_dns_entries\": 0,\n"
        "    \"sub_status_role_based_catch_all\": 0,\n"
        "    \"sub_status_mailbox_quota_exceeded\": 0,\n"
        "    \"sub_status_forcible_disconnect\": 0,\n"
        "    \"sub_status_failed_smtp_connection\": 0,\n"
        "    \"sub_status_accept_all\": 0,\n"
        "    \"sub_status_gold\": 0,\n"
        "    \"sub_status_role_based_accept_all\": 0,\n"
        "    \"start_date\": \"1/1/2018\",\n"
        "    \"end_date\": \"12/12/2019\"\n"
        "}";
    struct json_object* j = json_tokener_parse(json);
    TEST_ASSERT_NOT_NULL_MESSAGE(j, "parse api usage JSON");
    ZBGetApiUsageResponse r = zb_get_api_usage_response_from_json(j);
    TEST_ASSERT_EQUAL_INT(3, r.total);
    TEST_ASSERT_EQUAL_INT(1, r.status_valid);
    TEST_ASSERT_EQUAL_INT(2, r.status_invalid);
    TEST_ASSERT_EQUAL_INT(2, r.sub_status_mailbox_not_found);
    TEST_ASSERT_EQUAL_INT(0, r.sub_status_gold);
    TEST_ASSERT_EQUAL_INT(0, r.sub_status_role_based_accept_all);
    ZBGetApiUsageResponse expected = zb_get_api_usage_response_from_json(json_tokener_parse(json));
    TEST_ASSERT_EQUAL_INT(1, compare_zb_get_api_usage_response(&expected, &r));
}

void test_validate_email_invalid(void)
{
    response_json = "{\"error\":\"Invalid API key or your account ran out of credits\"}";

    get_http_code_fake.return_val = 400;

    expected_error_response = parse_error(response_json);
    validate_email(zb, "valid@example.com", "127.0.0.1", on_success_validate_invalid, on_error_invalid);
}

void test_sub_status_ai_agent_mailbox(void)
{
    // Returned under both valid and catch-all; the mapping is status-independent.
    TEST_ASSERT_EQUAL_INT(AiAgentMailbox, sub_status_from_string("ai_agent_mailbox"));
}

void test_sub_status_ai_agent_mailbox_parsed_from_response(void)
{
    const char* valid_json =
        "{\n"
        "    \"address\": \"agent@example.com\",\n"
        "    \"status\": \"valid\",\n"
        "    \"sub_status\": \"ai_agent_mailbox\"\n"
        "}";
    ZBValidateResponse parsed = zb_validate_response_from_json(json_tokener_parse(valid_json));
    TEST_ASSERT_EQUAL_INT(AiAgentMailbox, parsed.sub_status);

    const char* catch_all_json =
        "{\n"
        "    \"address\": \"agent@example.com\",\n"
        "    \"status\": \"catch-all\",\n"
        "    \"sub_status\": \"ai_agent_mailbox\"\n"
        "}";
    ZBValidateResponse parsed_catch_all = zb_validate_response_from_json(json_tokener_parse(catch_all_json));
    TEST_ASSERT_EQUAL_INT(AiAgentMailbox, parsed_catch_all.sub_status);
}

void test_sub_status_unknown_falls_back_to_none(void)
{
    // sub_status_from_string ends in `return None`, so a sub_status added to
    // the API after this SDK shipped maps to None rather than reading past the
    // end of the chain or leaving the field uninitialised.
    TEST_ASSERT_EQUAL_INT(None, sub_status_from_string("some_future_sub_status"));
}

void test_validate_response_reads_domain_info(void)
{
    // domain_info=true adds these two to a validate result.
    const char* json =
        "{\n"
        "    \"address\": \"valid@example.com\",\n"
        "    \"status\": \"valid\",\n"
        "    \"sub_status\": \"\",\n"
        "    \"domain_website_exists\": \"true\",\n"
        "    \"domain_registrant_company_name\": \"Example Inc.\"\n"
        "}";
    json_object* j = json_tokener_parse(json);
    ZBValidateResponse parsed = zb_validate_response_from_json(j);
    TEST_ASSERT_EQUAL_STRING("true", parsed.domain_website_exists);
    TEST_ASSERT_EQUAL_STRING("Example Inc.", parsed.domain_registrant_company_name);
    TEST_ASSERT_EQUAL_STRING("", parsed.message);

    char* text = zb_validate_response_to_string(&parsed);
    TEST_ASSERT_NOT_NULL(text);
    TEST_ASSERT_NOT_NULL(strstr(text, "domain_website_exists='true'"));
    TEST_ASSERT_NOT_NULL(strstr(text, "domain_registrant_company_name='Example Inc.'"));
    free(text);

    ZBValidateResponse other = parsed;
    other.domain_registrant_company_name = "Someone Else";
    TEST_ASSERT_EQUAL_INT(0, compare_zb_validate_response(&parsed, &other));

    ZBValidateResponse empty = new_zb_validate_response();
    TEST_ASSERT_EQUAL_STRING("", empty.domain_website_exists);
    TEST_ASSERT_EQUAL_STRING("", empty.domain_registrant_company_name);
    TEST_ASSERT_EQUAL_STRING("", empty.message);
    json_object_put(j);
}

static ZBValidateResponse parse_validate_text(const char* text, json_object** keep)
{
    *keep = json_tokener_parse(text);
    TEST_ASSERT_NOT_NULL_MESSAGE(*keep, text);
    zb_shape_reset();
    return zb_validate_response_from_json(*keep);
}

void test_validate_response_reads_domain_detected_services(void)
{
    json_object* j;
    ZBValidateResponse r = parse_validate_text(
        "{\"address\":\"a@example.com\",\"status\":\"valid\","
        "\"domain_detected_services\":{"
        "\"integrations\":[{\"name\":\"Stripe\",\"key\":\"stripe\",\"category\":\"Developer & Cloud\"}],"
        "\"services\":[{\"name\":\"Miro\",\"key\":\"miro\",\"category\":\"Productivity\"},"
        "{\"name\":\"Loom\",\"key\":\"loom\",\"category\":\"Productivity\"}]}}", &j);
    TEST_ASSERT_NULL(zb_shape_error_field());
    TEST_ASSERT_NOT_NULL(r.domain_detected_services);
    TEST_ASSERT_EQUAL_INT(1, r.domain_detected_services->integrations.size);
    TEST_ASSERT_EQUAL_STRING("stripe", r.domain_detected_services->integrations.data[0].key);
    TEST_ASSERT_EQUAL_STRING("Developer & Cloud", r.domain_detected_services->integrations.data[0].category);
    TEST_ASSERT_EQUAL_INT(2, r.domain_detected_services->services.size);
    TEST_ASSERT_EQUAL_STRING("Loom", r.domain_detected_services->services.data[1].name);

    /* to_string, compare and the deep copy walk the new object. */
    char* text = zb_validate_response_to_string(&r);
    TEST_ASSERT_NOT_NULL(text);
    TEST_ASSERT_NOT_NULL(strstr(text, "domain_detected_services=ZBDomainDetectedServices{"));
    TEST_ASSERT_NOT_NULL(strstr(text, "key='miro'"));
    free(text);
    ZBDomainDetectedServices* copy = zb_domain_detected_services_copy(r.domain_detected_services);
    TEST_ASSERT_TRUE(copy != r.domain_detected_services);
    TEST_ASSERT_EQUAL_INT(1, zb_domain_detected_services_compare(copy, r.domain_detected_services));
    free(copy->services.data[0].key);
    copy->services.data[0].key = strdup("other");
    TEST_ASSERT_EQUAL_INT(0, zb_domain_detected_services_compare(copy, r.domain_detected_services));
    zb_domain_detected_services_free(copy);
    zb_validate_response_free(&r);
    json_object_put(j);

    /* Empty lists: present, with zero entries. */
    r = parse_validate_text(
        "{\"address\":\"a@example.com\",\"status\":\"valid\","
        "\"domain_detected_services\":{\"integrations\":[],\"services\":[]}}", &j);
    TEST_ASSERT_NULL(zb_shape_error_field());
    TEST_ASSERT_NOT_NULL(r.domain_detected_services);
    TEST_ASSERT_EQUAL_INT(0, r.domain_detected_services->integrations.size);
    TEST_ASSERT_EQUAL_INT(0, r.domain_detected_services->services.size);
    zb_validate_response_free(&r);
    json_object_put(j);

    /* null and absent both read as NULL. */
    r = parse_validate_text(
        "{\"address\":\"a@example.com\",\"status\":\"valid\",\"domain_detected_services\":null}", &j);
    TEST_ASSERT_NULL(zb_shape_error_field());
    TEST_ASSERT_NULL(r.domain_detected_services);
    zb_validate_response_free(&r);
    json_object_put(j);
    r = parse_validate_text("{\"address\":\"a@example.com\",\"status\":\"valid\"}", &j);
    TEST_ASSERT_NULL(zb_shape_error_field());
    TEST_ASSERT_NULL(r.domain_detected_services);
    text = zb_validate_response_to_string(&r);
    TEST_ASSERT_NOT_NULL(strstr(text, "domain_detected_services=null"));
    free(text);
    zb_validate_response_free(&r);
    json_object_put(j);
}

void test_validate_response_rejects_wrong_domain_detected_services_types(void)
{
    const char* bodies[] = {
        "\"domain_detected_services\":\"x\"",
        "\"domain_detected_services\":{\"integrations\":{}}",
        "\"domain_detected_services\":{\"services\":[\"x\"]}",
        "\"domain_detected_services\":{\"services\":[{\"name\":1}]}",
    };
    const char* fields[] = {
        "domain_detected_services",
        "domain_detected_services.integrations",
        "domain_detected_services.services",
        "name",
    };
    for (size_t i = 0; i < sizeof bodies / sizeof bodies[0]; i++) {
        char text[256];
        json_object* j;
        snprintf(text, sizeof text, "{\"address\":\"a@example.com\",\"status\":\"valid\",%s}", bodies[i]);
        ZBValidateResponse r = parse_validate_text(text, &j);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(fields[i], zb_shape_error_field(), text);
        zb_validate_response_free(&r);
        json_object_put(j);
    }
    zb_shape_reset();
}

void test_validate_batch_deep_copies_domain_detected_services(void)
{
    const char* json =
        "{\"email_batch\":[{\"address\":\"a@example.com\",\"status\":\"valid\","
        "\"domain_detected_services\":{\"integrations\":[{\"name\":\"Stripe\",\"key\":\"stripe\","
        "\"category\":\"Dev\"}],\"services\":[]}},"
        "{\"address\":\"b@example.com\",\"status\":\"valid\"}],\"errors\":[]}";
    json_object* j = json_tokener_parse(json);
    ZBValidateBatchResponse parsed = zb_validate_batch_response_from_json(j);
    json_object_put(j);  // the batch result holds its own copies
    TEST_ASSERT_EQUAL_size_t(2, parsed.email_batch.size);
    TEST_ASSERT_NOT_NULL(parsed.email_batch.data[0].domain_detected_services);
    TEST_ASSERT_EQUAL_STRING("stripe",
        parsed.email_batch.data[0].domain_detected_services->integrations.data[0].key);
    TEST_ASSERT_NULL(parsed.email_batch.data[1].domain_detected_services);
    validate_response_vector_free(&parsed.email_batch);
    validate_error_vector_free(&parsed.errors);
}

void test_validate_response_to_string_includes_every_field(void)
{
    // One distinct value per member, so a field left out of the format
    // string (or printed in the wrong slot) shows up as a missing substring.
    ZBValidateResponse r = new_zb_validate_response();
    r.address = "addr@example.com";
    r.status = Valid;
    r.sub_status = AliasAddress;
    r.account = "acct";
    r.domain = "example.com";
    r.did_you_mean = "dym@example.com";
    r.domain_age_days = "9000";
    r.active_in_days = "30";
    r.active_first_seen = "2024-01-02";
    r.free_email = true;
    r.mx_found = true;
    r.mx_record = "mx.example.com";
    r.smtp_provider = "smtp-provider";
    r.catchall_domain = true;
    r.catchall_domain_set = true;
    r.first_name = "First";
    r.last_name = "Last";
    r.gender = "female";
    r.city = "City";
    r.region = "Region";
    r.zip_code = "12345";
    r.country = "Country";
    r.processed_at = "2026-11-11 00:00:00.000";
    r.error = "err";
    r.domain_website_exists = "true";
    r.domain_registrant_company_name = "Example Inc.";
    r.message = "msg";

    char* text = zb_validate_response_to_string(&r);
    TEST_ASSERT_NOT_NULL(text);

    char expected[64];
    snprintf(expected, sizeof expected, "status=%d,", Valid);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(text, expected), text);
    snprintf(expected, sizeof expected, "sub_status=%d,", AliasAddress);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(text, expected), text);

    const char* parts[] = {
        "address='addr@example.com'",
        "account='acct'",
        "domain='example.com'",
        "did_you_mean='dym@example.com'",
        "domain_age_days='9000'",
        "active_in_days='30'",
        "active_first_seen='2024-01-02'",
        "free_email=1",
        "mx_found=1",
        "mx_record='mx.example.com'",
        "smtp_provider='smtp-provider'",
        "catchall_domain=1",
        "catchall_domain_set=1",
        "first_name='First'",
        "last_name='Last'",
        "gender='female'",
        "city='City'",
        "region='Region'",
        "zip_code='12345'",
        "country='Country'",
        "processed_at='2026-11-11 00:00:00.000'",
        "error='err'",
        "domain_website_exists='true'",
        "domain_registrant_company_name='Example Inc.'",
        "message='msg'",
    };
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(text, parts[i]), parts[i]);
    }
    free(text);
}

void test_validate_response_reads_greylist_message(void)
{
    // A repeated greylist_processing validate answers with nothing but "Message".
    const char* json = "{\"Message\":\"Greylist validation still in progress. Please try again later.\"}";
    json_object* j = json_tokener_parse(json);
    ZBValidateResponse parsed = zb_validate_response_from_json(j);
    TEST_ASSERT_EQUAL_STRING("Greylist validation still in progress. Please try again later.", parsed.message);
    TEST_ASSERT_EQUAL_STRING("", parsed.address);
    TEST_ASSERT_EQUAL_INT(UnknownValue, parsed.status);
    json_object_put(j);
}

void test_validate_batch_copies_domain_info_and_message(void)
{
    const char* json =
        "{\"email_batch\":[{\"address\":\"valid@example.com\",\"status\":\"valid\","
        "\"domain_website_exists\":\"true\",\"domain_registrant_company_name\":\"Example Inc.\"}],"
        "\"errors\":[]}";
    json_object* j = json_tokener_parse(json);
    ZBValidateBatchResponse parsed = zb_validate_batch_response_from_json(j);
    json_object_put(j);  // the batch result holds its own copies
    TEST_ASSERT_EQUAL_size_t(1, parsed.email_batch.size);
    TEST_ASSERT_EQUAL_STRING("true", parsed.email_batch.data[0].domain_website_exists);
    TEST_ASSERT_EQUAL_STRING("Example Inc.", parsed.email_batch.data[0].domain_registrant_company_name);
    TEST_ASSERT_EQUAL_STRING("", parsed.email_batch.data[0].message);
    validate_response_vector_free(&parsed.email_batch);
    validate_error_vector_free(&parsed.errors);
}

void test_validate_email_valid(void)
{
    response_json = "{\n"
        "    \"address\": \"valid@example.com\",\n"
        "    \"status\": \"valid\",\n"
        "    \"sub_status\": \"\",\n"
        "    \"free_email\": false,\n"
        "    \"did_you_mean\": null,\n"
        "    \"account\": null,\n"
        "    \"domain\": null,\n"
        "    \"domain_age_days\": \"9692\",\n"
        "    \"smtp_provider\": \"example\",\n"
        "    \"catchall_domain\": false,\n"
        "    \"mx_found\": \"true\",\n"
        "    \"mx_record\": \"mx.example.com\",\n"
        "    \"firstname\": \"zero\",\n"
        "    \"lastname\": \"bounce\",\n"
        "    \"gender\": \"male\",\n"
        "    \"country\": null,\n"
        "    \"region\": null,\n"
        "    \"city\": null,\n"
        "    \"zipcode\": null,\n"
        "    \"processed_at\": \"2023-04-05 13:29:47.553\"\n"
        "}";

    get_http_code_fake.return_val = 200;

    expected_validate_response = zb_validate_response_from_json(json_tokener_parse(response_json));
    validate_email(zb, "valid@example.com", "127.0.0.1", on_success_validate_valid, on_error_valid);
}

void test_validate_email_batch_invalid(void)
{
    response_json = "{\"Message\":\"Missing parameter: email_address.\"}";

    get_http_code_fake.return_val = 400;

    expected_error_response = parse_error(response_json);

    EmailToValidateVector emails = email_to_validate_vector_init();

    validate_email_batch(zb, emails, on_success_validate_batch_invalid, on_error_invalid);
}

void test_validate_email_with_options_query_params(void)
{
    response_json = "{\"address\":\"valid@example.com\",\"status\":\"valid\",\"sub_status\":\"\",\"processed_at\":\"2023-04-05 13:29:47.553\"}";

    get_http_code_fake.return_val = 200;

    expected_validate_response = zb_validate_response_from_json(json_tokener_parse(response_json));

    ZBValidateOptions options = new_validate_options();
    options.timeout = 30;
    options.activity_data = 1;
    options.verify_plus = 0;

    validate_email_with_options(
        zb, "valid@example.com", "", &options, on_success_validate_valid, on_error_valid
    );

    const char* url = zero_bounce_get_last_request_url_for_test();
    TEST_ASSERT_NOT_NULL(url);
    TEST_ASSERT_NOT_NULL(strstr(url, "timeout=30"));
    TEST_ASSERT_NOT_NULL(strstr(url, "activity_data=true"));
    TEST_ASSERT_NOT_NULL(strstr(url, "verify_plus=false"));
}

void test_validate_email_with_options_post_form(void)
{
    response_json = "{\"address\":\"valid@example.com\",\"status\":\"valid\",\"sub_status\":\"\",\"processed_at\":\"2023-04-05 13:29:47.553\"}";

    get_http_code_fake.return_val = 200;

    expected_validate_response = zb_validate_response_from_json(json_tokener_parse(response_json));

    ZBValidateOptions options = new_validate_options();
    options.use_post = 1;
    options.timeout = 30;

    validate_email_with_options(
        zb, "valid@example.com", "", &options, on_success_validate_valid, on_error_valid
    );

    const char* url = zero_bounce_get_last_request_url_for_test();
    TEST_ASSERT_NOT_NULL(url);
    TEST_ASSERT_NOT_NULL(strstr(url, "/validate"));

    const char* body = zero_bounce_get_last_post_body_for_test();
    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "api_key="));
    TEST_ASSERT_NOT_NULL(strstr(body, "email="));
    TEST_ASSERT_NOT_NULL(strstr(body, "timeout=30"));
}

void test_list_s3_files_valid(void)
{
    response_json = "[{\"name\":\"uploads/list.csv\",\"size\":100,\"last_modified\":\"2024-01-01T00:00:00Z\"}]";
    last_raw_json_response = NULL;

    get_http_code_fake.return_val = 200;

    list_s3_files(zb, "my-bucket", "list", on_success_raw_json, on_error_valid);

    const char* url = zero_bounce_get_last_request_url_for_test();
    TEST_ASSERT_NOT_NULL(url);
    TEST_ASSERT_NOT_NULL(strstr(url, "/listS3files"));
    TEST_ASSERT_NOT_NULL(strstr(url, "bucket=my-bucket"));
    TEST_ASSERT_NOT_NULL(strstr(url, "search=list"));
    TEST_ASSERT_NOT_NULL(last_raw_json_response);
    TEST_ASSERT_NOT_NULL(strstr(last_raw_json_response, "uploads/list.csv"));
}

void test_validate_email_batch_with_options_body(void)
{
    response_json = "{\"email_batch\":[],\"errors\":[]}";

    get_http_code_fake.return_val = 200;

    expected_validate_batch_response = zb_validate_batch_response_from_json(json_tokener_parse(response_json));

    EmailToValidateVector emails = email_to_validate_vector_init();
    ZBEmailToValidate email = {"valid@example.com", "1.1.1.1"};
    email_to_validate_vector_append(&emails, email);

    ZBValidateOptions options = new_validate_options();
    options.timeout = 60;
    options.verify_plus = 1;

    validate_email_batch_with_options(
        zb, emails, &options, on_success_validate_batch_valid, on_error_valid
    );

    const char* body = zero_bounce_get_last_post_body_for_test();
    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "\"timeout\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "60"));
    TEST_ASSERT_NOT_NULL(strstr(body, "\"verify_plus\""));
    TEST_ASSERT_NOT_NULL(strstr(body, "true"));

    email_to_validate_vector_free(&emails);
}

void test_validate_email_batch_uses_api_url(void)
{
    response_json = "{\"email_batch\":[],\"errors\":[]}";

    get_http_code_fake.return_val = 200;

    expected_validate_batch_response = zb_validate_batch_response_from_json(json_tokener_parse(response_json));

    EmailToValidateVector emails = email_to_validate_vector_init();
    ZBEmailToValidate email = {"valid@example.com", "1.1.1.1"};
    email_to_validate_vector_append(&emails, email);

    validate_email_batch(zb, emails, on_success_validate_batch_valid, on_error_valid);

    const char* url = zero_bounce_get_last_request_url_for_test();
    TEST_ASSERT_NOT_NULL(url);
    TEST_ASSERT_EQUAL_STRING("https://api.zerobounce.net/v2/validatebatch", url);
    TEST_ASSERT_NULL(strstr(url, "bulkapi"));

    email_to_validate_vector_free(&emails);
}

void test_validate_email_batch_valid(void)
{
    response_json = "{\n"
        "    \"email_batch\": [\n"
        "        {\n"
        "            \"address\": \"valid@example.com\",\n"
        "            \"status\": \"valid\",\n"
        "            \"sub_status\": \"\",\n"
        "            \"free_email\": false,\n"
        "            \"did_you_mean\": null,\n"
        "            \"account\": null,\n"
        "            \"domain\": null,\n"
        "            \"domain_age_days\": \"9692\",\n"
        "            \"smtp_provider\": \"example\",\n"
        "            \"mx_found\": \"true\",\n"
        "            \"mx_record\": \"mx.example.com\",\n"
        "            \"firstname\": \"zero\",\n"
        "            \"lastname\": \"bounce\",\n"
        "            \"gender\": \"male\",\n"
        "            \"country\": null,\n"
        "            \"region\": null,\n"
        "            \"city\": null,\n"
        "            \"zipcode\": null,\n"
        "            \"processed_at\": \"2023-04-05 14:35:24.051\"\n"
        "        },\n"
        "        {\n"
        "            \"address\": \"invalid@example.com\",\n"
        "            \"status\": \"invalid\",\n"
        "            \"sub_status\": \"mailbox_not_found\",\n"
        "            \"free_email\": false,\n"
        "            \"did_you_mean\": null,\n"
        "            \"account\": null,\n"
        "            \"domain\": null,\n"
        "            \"domain_age_days\": \"9692\",\n"
        "            \"smtp_provider\": \"example\",\n"
        "            \"mx_found\": \"true\",\n"
        "            \"mx_record\": \"mx.example.com\",\n"
        "            \"firstname\": \"zero\",\n"
        "            \"lastname\": \"bounce\",\n"
        "            \"gender\": \"male\",\n"
        "            \"country\": null,\n"
        "            \"region\": null,\n"
        "            \"city\": null,\n"
        "            \"zipcode\": null,\n"
        "            \"processed_at\": \"2023-04-05 14:35:24.051\"\n"
        "        }\n"
        "    ],\n"
        "    \"errors\": []\n"
        "}";

    get_http_code_fake.return_val = 200;

    expected_validate_batch_response = zb_validate_batch_response_from_json(json_tokener_parse(response_json));

    EmailToValidateVector emails = email_to_validate_vector_init();

    ZBEmailToValidate email_1 = {"valid@example.com", "1.1.1.1"};
    email_to_validate_vector_append(&emails, email_1);

    ZBEmailToValidate email_2 = {"invalid@example.com", ""};
    email_to_validate_vector_append(&emails, email_2);

    validate_email_batch(zb, emails, on_success_validate_batch_valid, on_error_valid);

    email_to_validate_vector_free(&emails);
}

void test_send_file_invalid(void)
{
    response_json = "{\"success\":\"False\",\"message\":[\"api_key is invalid\"]}";

    get_http_code_fake.return_val = 401;

    expected_error_response = parse_error(response_json);

    SendFileOptions options = new_send_file_options();

    send_file(zb, "../email_file.csv", 1, options, on_success_send_file_invalid, on_error_invalid);
}

void test_send_file_valid(void)
{
    response_json = "{"
        "    \"success\": true,"
        "    \"message\": \"File Accepted\","
        "    \"file_name\": \"email_file.csv\","
        "    \"file_id\": \"aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff\""
        "}";

    get_http_code_fake.return_val = 201;

    expected_send_file_response = zb_send_file_response_from_json(json_tokener_parse(response_json));

    SendFileOptions options = new_send_file_options();

    send_file(zb, "../email_file.csv", 1, options, on_success_send_file_valid, on_error_valid);
}

void test_file_status_invalid(void)
{
    response_json = "{\"success\":\"False\",\"message\":[\"api_key is invalid\"]}";

    get_http_code_fake.return_val = 401;

    expected_error_response = parse_error(response_json);

    file_status(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", on_success_file_status_invalid, on_error_invalid);
}

void test_file_status_valid(void)
{
    response_json = "{\n"
        "    \"success\": true,\n"
        "    \"file_id\": \"aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff\",\n"
        "    \"file_name\": \"email_file.csv\",\n"
        "    \"upload_date\": \"10/20/2018 4:35:58 PM\",\n"
        "    \"file_status\": \"Complete\",\n"
        "    \"complete_percentage\": \"100%\",\n"
        "    \"error_reason\": null,\n"
        "    \"return_url\": \"Your return URL if provided when calling sendfile API\"\n"
        "}";

    get_http_code_fake.return_val = 200;

    expected_file_status_response = zb_file_status_response_from_json(json_tokener_parse(response_json));

    file_status(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", on_success_file_status_valid, on_error_valid);
}

void test_get_file_invalid(void)
{
    response_json = "{\"success\":false,\"message\":\"File deleted.\"}";

    get_http_code_fake.return_val = 400;
    get_content_type_value_fake.return_val = "application/json";

    expected_error_response = parse_error(response_json);

    get_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", zb_test_dl("file.csv"), on_success_get_file_invalid, on_error_invalid);
}

void test_get_file_valid(void)
{
    response_json =
        "\"Email Address\",\"First Name\",\"Last Name\",\"Gender\",\"ZB Status\",\"ZB Sub Status\",\"ZB Account\",\"ZB Domain\",\"ZB First Name\",\"ZB Last Name\",\"ZB Gender\",\"ZB Free Email\",\"ZB MX Found\",\"ZB MX Record\",\"ZB SMTP Provider\",\"ZB Did You Mean\"\n"
        "\"valid@example.com\",\"zero\",\"bounce\",\"\",\"valid\",\"\",\"\",\"\",\"zero\",\"bounce\",\"male\",\"False\",\"true\",\"mx.example.com\",\"example\",\"\"\n";

    get_http_code_fake.return_val = 200;
    mock_content_type = "application/octet-stream";

    expected_get_file_response = new_zb_get_file_response();
    expected_get_file_response.success = true;
    expected_get_file_response.local_file_path = zb_test_dl("file.csv");

    get_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", zb_test_dl("file.csv"), on_success_get_file_valid, on_error_valid);
}

void test_get_file_json_error_http_200(void)
{
    response_json = "{\"success\":false,\"message\":\"not ready\"}";

    get_http_code_fake.return_val = 200;
    mock_content_type = "application/json";

    expected_error_response = parse_error("not ready");

    get_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", zb_test_dl("file.csv"), on_success_get_file_invalid, on_error_invalid);
}

void test_get_file_json_indicates_helper(void)
{
    TEST_ASSERT_TRUE(zb_get_file_json_indicates_error("{\"success\":false,\"message\":\"\"}"));
    TEST_ASSERT_FALSE(zb_get_file_json_indicates_error("{\"file_id\":\"x\"}"));
    TEST_ASSERT_TRUE(zb_get_file_json_indicates_error("\xEF\xBB\xBF{\"Error\":\"Invalid API key\"}"));
    TEST_ASSERT_TRUE(zb_get_file_json_indicates_error("\xC2\xA0{\"success\":false}"));
    TEST_ASSERT_FALSE(zb_get_file_json_indicates_error("\xEF\xBB\xBF{\"file_id\":\"x\"}"));
}

void test_get_file_with_options_validation(void)
{
    response_json =
        "\"Email Address\",\"First Name\"\n"
        "\"valid@example.com\",\"zero\"\n";

    get_http_code_fake.return_val = 200;
    mock_content_type = "application/octet-stream";

    expected_get_file_response = new_zb_get_file_response();
    expected_get_file_response.success = true;
    expected_get_file_response.local_file_path = zb_test_dl("file.csv");

    GetFileOptions opts = new_get_file_options();
    opts.download_type = ZB_DOWNLOAD_TYPE_COMBINED;
    opts.activity_data = 1;

    get_file_with_options(
        zb,
        "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff",
        zb_test_dl("file.csv"),
        &opts,
        on_success_get_file_valid,
        on_error_valid
    );
}

void test_delete_file_invalid(void)
{
    response_json = "{\"success\":false,\"message\":\"File cannot be found.\"}";

    get_http_code_fake.return_val = 400;

    expected_error_response = parse_error(response_json);

    delete_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", on_success_delete_file_invalid, on_error_invalid);
}

void test_delete_file_valid(void)
{
    response_json = "{\n"
        "    \"success\": true,\n"
        "    \"message\": \"File Deleted\",\n"
        "    \"file_name\": \"test2\",\n"
        "    \"file_id\": \"b222a0fd-90d5-416c-8f1a-9cc3851fc823\"\n"
        "}";

    get_http_code_fake.return_val = 200;

    expected_delete_file_response = zb_delete_file_response_from_json(json_tokener_parse(response_json));

    delete_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", on_success_delete_file_valid, on_error_valid);
}

void test_scoring_send_file_invalid(void)
{
    response_json = "{\"success\":\"False\",\"message\":[\"api_key is invalid\"]}";

    get_http_code_fake.return_val = 401;

    expected_error_response = parse_error(response_json);

    SendFileOptions options = new_send_file_options();

    scoring_send_file(zb, "../email_file.csv", 1, options, on_success_send_file_invalid, on_error_invalid);
}

void test_scoring_send_file_valid(void)
{
    response_json = "{"
        "    \"success\": true,"
        "    \"message\": \"File Accepted\","
        "    \"file_name\": \"email_file.csv\","
        "    \"file_id\": \"aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff\""
        "}";

    get_http_code_fake.return_val = 201;

    expected_send_file_response = zb_send_file_response_from_json(json_tokener_parse(response_json));

    SendFileOptions options = new_send_file_options();

    scoring_send_file(zb, "../email_file.csv", 1, options, on_success_send_file_valid, on_error_valid);
}

void test_scoring_file_status_invalid(void)
{
    response_json = "{\"success\":\"False\",\"message\":[\"api_key is invalid\"]}";

    get_http_code_fake.return_val = 401;

    expected_error_response = parse_error(response_json);

    scoring_file_status(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", on_success_file_status_invalid, on_error_invalid);
}

void test_scoring_file_status_valid(void)
{
    response_json = "{\n"
        "    \"success\": true,\n"
        "    \"file_id\": \"aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff\",\n"
        "    \"file_name\": \"email_file.csv\",\n"
        "    \"upload_date\": \"10/20/2018 4:35:58 PM\",\n"
        "    \"file_status\": \"Complete\",\n"
        "    \"complete_percentage\": \"100%\",\n"
        "    \"error_reason\": null,\n"
        "    \"return_url\": \"Your return URL if provided when calling sendfile API\"\n"
        "}";

    get_http_code_fake.return_val = 200;

    expected_file_status_response = zb_file_status_response_from_json(json_tokener_parse(response_json));

    scoring_file_status(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", on_success_file_status_valid, on_error_valid);
}

void test_scoring_get_file_invalid(void)
{
    response_json = "{\"success\":false,\"message\":\"File deleted.\"}";

    get_http_code_fake.return_val = 400;
    get_content_type_value_fake.return_val = "application/json";

    expected_error_response = parse_error(response_json);

    scoring_get_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", zb_test_dl("scoring_file.csv"), on_success_get_file_invalid, on_error_invalid);
}

void test_scoring_get_file_valid(void)
{
    response_json =
        "\"email\",\"firstname\",\"lastname\",\"ZeroBounceQualityScore\"\n"
        "\"valid@example.com\",\"zero\",\"bounce\",\"10\"";

    get_http_code_fake.return_val = 200;
    mock_content_type = "application/octet-stream";

    expected_get_file_response = new_zb_get_file_response();
    expected_get_file_response.success = true;
    expected_get_file_response.local_file_path = zb_test_dl("scoring_file.csv");

    scoring_get_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", zb_test_dl("scoring_file.csv"), on_success_get_file_valid, on_error_valid);
}

void test_scoring_delete_file_invalid(void)
{
    response_json = "{\"success\":false,\"message\":\"File cannot be found.\"}";

    get_http_code_fake.return_val = 400;

    expected_error_response = parse_error(response_json);

    scoring_delete_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", on_success_delete_file_invalid, on_error_invalid);
}

void test_scoring_delete_file_valid(void)
{
    response_json = "{\n"
        "    \"success\": true,\n"
        "    \"message\": \"File Deleted\",\n"
        "    \"file_name\": \"test2\",\n"
        "    \"file_id\": \"b222a0fd-90d5-416c-8f1a-9cc3851fc823\"\n"
        "}";

    get_http_code_fake.return_val = 200;

    expected_delete_file_response = zb_delete_file_response_from_json(json_tokener_parse(response_json));

    scoring_delete_file(zb, "aaaaaaaa-zzzz-xxxx-yyyy-5003727fffff", on_success_delete_file_valid, on_error_valid);
}

void test_find_email_status_invalid_payload(void) {
    response_json = "{\n"
        "    \"email\": \"\",\n"
        "    \"email_confidence\": \"high\",\n"
        "    \"domain\": \"example.com\",\n"
        "    \"company_name\": \"\",\n"
        "    \"did_you_mean\": \"\",\n"
        "    \"failure_reason\": \"\"\n"
        "}";

    // de-serialization testing
    ZBFindEmailResponse response_obj = zb_find_email_response_from_json(
        json_tokener_parse(response_json)
    );
    TEST_ASSERT_EQUAL_STRING("", response_obj.email);
    TEST_ASSERT_EQUAL_STRING("example.com", response_obj.domain);

    // request checking
    get_http_code_fake.return_val = 200;
    expected_find_email_response = response_obj;
    find_email_by_domain_first_middle_last_name(
        zb, "example.com", "John", "", "Doe",
        on_success_find_email_valid,
        on_error_valid
    );
    zb_find_email_response_free(&response_obj);
}

void test_find_email_status_valid_payload(void) {
    response_json = "{\n"
        "    \"email\": \"john.doe@example.com\",\n"
        "    \"email_confidence\": \"high\",\n"
        "    \"domain\": \"example.com\",\n"
        "    \"company_name\": \"\",\n"
        "    \"did_you_mean\": \"\",\n"
        "    \"failure_reason\": \"\"\n"
        "}";

    // de-serialization testing
    ZBFindEmailResponse response_obj = zb_find_email_response_from_json(
        json_tokener_parse(response_json)
    );
    TEST_ASSERT_EQUAL_STRING("john.doe@example.com", response_obj.email);
    TEST_ASSERT_EQUAL_STRING("example.com", response_obj.domain);

    // request checking
    get_http_code_fake.return_val = 200;
    expected_find_email_response = response_obj;
    find_email_by_domain_first_middle_last_name(
        zb, "example.com", "John", "", "Doe",
        on_success_find_email_valid,
        on_error_valid
    );
    zb_find_email_response_free(&response_obj);
}


void test_search_domain_status_invalid_payload(void) {
    response_json = "{\n"
        "    \"domain\": \"example.com\",\n"
        "    \"company_name\": \"\",\n"
        "    \"format\": \"unknown\",\n"
        "    \"confidence\": \"undetermined\",\n"
        "    \"did_you_mean\": \"\",\n"
        "    \"failure_reason\": \"\",\n"
        "    \"other_domain_formats\": []\n"
        "}";

    // de-serialization testing
    ZBDomainSearchResponse response_obj = zb_domain_search_response_from_json(
        json_tokener_parse(response_json)
    );
    TEST_ASSERT_EQUAL_STRING("example.com", response_obj.domain);
    TEST_ASSERT_EQUAL_INT(0, response_obj.other_domain_formats.size);

    // request checking
    get_http_code_fake.return_val = 200;
    expected_domain_search_response = response_obj;
    search_domain_by_domain(
        zb, "example.com",
        on_success_search_domain_valid,
        on_error_valid
    );
    zb_domain_search_response_free(&response_obj);
}

void test_search_domain_status_valid_payload(void) {
    response_json = "{\n"
        "    \"domain\": \"example.com\",\n"
        "    \"company_name\": \"\",\n"
        "    \"format\": \"first.last\",\n"
        "    \"confidence\": \"high\",\n"
        "    \"did_you_mean\": \"\",\n"
        "    \"failure_reason\": \"\",\n"
        "    \"other_domain_formats\": [\n"
        "        {\n"
        "            \"format\": \"first_last\",\n"
        "            \"confidence\": \"high\"\n"
        "        },\n"
        "        {\n"
        "            \"format\": \"first\",\n"
        "            \"confidence\": \"medium\"\n"
        "        }\n"
        "    ]\n"
        "}";

    // de-serialization testing
    ZBDomainSearchResponse response_obj = zb_domain_search_response_from_json(
        json_tokener_parse(response_json)
    );
    TEST_ASSERT_EQUAL_STRING("example.com", response_obj.domain);
    TEST_ASSERT_EQUAL_STRING("", response_obj.company_name);
    TEST_ASSERT_EQUAL_INT(2, response_obj.other_domain_formats.size);
    TEST_ASSERT_EQUAL_STRING("first_last", response_obj.other_domain_formats.data[0].format);
    TEST_ASSERT_EQUAL_STRING("high", response_obj.other_domain_formats.data[0].confidence);
    TEST_ASSERT_EQUAL_STRING("first", response_obj.other_domain_formats.data[1].format);
    TEST_ASSERT_EQUAL_STRING("medium", response_obj.other_domain_formats.data[1].confidence);

    // request checking
    get_http_code_fake.return_val = 200;
    expected_domain_search_response = response_obj;
    search_domain_by_domain(
        zb, "example.com", 
        on_success_search_domain_valid,
        on_error_valid
    );
    zb_domain_search_response_free(&response_obj);
}


void test_score_email_valid(void) {
    response_json = "{\"email\":\"mark@gmail.com\",\"score\":10}";

    expected_score_email_response = zb_score_email_response_from_json(
        json_tokener_parse(response_json)
    );

    get_http_code_fake.return_val = 200;
    score_email(zb, "mark@gmail.com", on_success_score_email_valid, on_error_valid);

    const char* url = zero_bounce_get_last_request_url_for_test();
    TEST_ASSERT_NOT_NULL(url);
    TEST_ASSERT_NOT_NULL(strstr(url, "/scoring?"));
    TEST_ASSERT_NOT_NULL(strstr(url, "email="));
}

void test_validate_s3_file_valid(void) {
    response_json = "{\"success\":true,\"file_id\":\"s3-1\",\"message\":\"\"}";

    expected_send_file_response = zb_send_file_response_from_json(
        json_tokener_parse(response_json)
    );

    get_http_code_fake.return_val = 200;
    ValidateS3FileOptions options = new_validate_s3_file_options();
    options.file_name = "bucket/key.csv";
    /* LIVE: without a return_url the API answers 400 "Provided return URL is
       not permitted: None", so the SDK requires one. */
    options.return_url = "https://example.com/done";
    validate_s3_file(zb, &options, on_success_send_file_valid, on_error_valid);

    const char* url = zero_bounce_get_last_request_url_for_test();
    TEST_ASSERT_NOT_NULL(url);
    TEST_ASSERT_NOT_NULL(strstr(url, "/validateS3file"));

    const char* body = zero_bounce_get_last_post_body_for_test();
    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "file_name="));
    TEST_ASSERT_NOT_NULL(strstr(body, "return_url="));
}

void test_score_email_post_valid(void) {
    response_json = "{\"email\":\"mark@gmail.com\",\"score\":10}";

    expected_score_email_response = zb_score_email_response_from_json(
        json_tokener_parse(response_json)
    );

    get_http_code_fake.return_val = 200;
    score_email_post(zb, "mark@gmail.com", on_success_score_email_valid, on_error_valid);

    const char* url = zero_bounce_get_last_request_url_for_test();
    TEST_ASSERT_NOT_NULL(url);
    TEST_ASSERT_NOT_NULL(strstr(url, "/scoring"));

    const char* body = zero_bounce_get_last_post_body_for_test();
    TEST_ASSERT_NOT_NULL(body);
    TEST_ASSERT_NOT_NULL(strstr(body, "api_key="));
    TEST_ASSERT_NOT_NULL(strstr(body, "email="));
}

void test_search_domain_status_serialize_functions() {
    response_json = "{\n"
        "    \"domain\": \"example.com\",\n"
        "    \"company_name\": \"\",\n"
        "    \"format\": \"first.last\",\n"
        "    \"confidence\": \"high\",\n"
        "    \"did_you_mean\": \"\",\n"
        "    \"failure_reason\": \"\",\n"
        "    \"other_domain_formats\": [\n"
        "        {\n"
        "            \"format\": \"first_last\",\n"
        "            \"confidence\": \"high\"\n"
        "        },\n"
        "        {\n"
        "            \"format\": \"first\",\n"
        "            \"confidence\": \"medium\"\n"
        "        }\n"
        "    ]\n"
        "}";

    ZBDomainSearchResponse response_obj = zb_domain_search_response_from_json(
        json_tokener_parse(response_json)
    );

    char* string1 = zb_domain_format_to_string(&(response_obj.other_domain_formats.data[0]));
    TEST_ASSERT_NOT_NULL_MESSAGE(string1, "domain format serializing failed");

    char* string2 = zb_domain_format_vector_to_string(&(response_obj.other_domain_formats));
    TEST_ASSERT_NOT_NULL_MESSAGE(string2, "domain format vector serializing failed");
    TEST_ASSERT_GREATER_THAN_MESSAGE(
        2,
        strlen(string2),
        "domain format vector serializing is '[]' but is should not"
    );

    char* string3 = zb_domain_search_response_to_string(&response_obj);
    TEST_ASSERT_NOT_NULL_MESSAGE(string3, "find mail response serializing failed");

    free(string1);
    free(string2);
    free(string3);
    zb_domain_search_response_free(&response_obj);
}

/*
 * Memory: every string a *_from_json parser returns is a heap copy (default
 * included), so the matching *_free is safe on a response with its fields
 * present or missing. Run under ASan/LSan: a freed literal, a double free or a
 * leaked holder fails the run.
 */
static json_object* parse_or_fail(const char* text)
{
    json_object* j = json_tokener_parse(text);
    TEST_ASSERT_NOT_NULL_MESSAGE(j, text);
    return j;
}

void test_validate_response_free_present_and_missing(void)
{
    const char* bodies[] = {
        "{\"address\":\"a@b.c\",\"status\":\"valid\",\"sub_status\":\"role_based\",\"account\":\"a\","
        "\"domain\":\"b.c\",\"did_you_mean\":\"x\",\"domain_age_days\":\"1\",\"active_in_days\":\"2\","
        "\"active_first_seen\":\"3\",\"free_email\":true,\"mx_found\":\"true\",\"mx_record\":\"mx\","
        "\"smtp_provider\":\"p\",\"catchall_domain\":true,\"firstname\":\"f\",\"lastname\":\"l\","
        "\"gender\":\"g\",\"city\":\"c\",\"region\":\"r\",\"zipcode\":\"z\",\"country\":\"C\","
        "\"processed_at\":\"t\",\"error\":\"e\",\"domain_website_exists\":\"true\","
        "\"domain_registrant_company_name\":\"co\",\"Message\":\"m\"}",
        "{}",
        "{\"address\":\"a@b.c\",\"status\":null,\"mx_found\":\"FALSE\"}",
    };
    for (size_t i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        json_object* j = parse_or_fail(bodies[i]);
        ZBValidateResponse r = zb_validate_response_from_json(j);
        json_object_put(j);
        TEST_ASSERT_NOT_NULL(r.address);
        TEST_ASSERT_NOT_NULL(r.message);
        if (i == 0) {
            TEST_ASSERT_EQUAL_STRING("a@b.c", r.address);
            TEST_ASSERT_EQUAL_INT(Valid, r.status);
            TEST_ASSERT_EQUAL_INT(RoleBased, r.sub_status);
            TEST_ASSERT_TRUE(r.mx_found);
            TEST_ASSERT_EQUAL_STRING("m", r.message);
        } else {
            TEST_ASSERT_EQUAL_STRING("", r.account);
        }
        zb_validate_response_free(&r);
        TEST_ASSERT_NULL(r.address);
        TEST_ASSERT_NULL(r.message);
        zb_validate_response_free(&r);  /* idempotent */
    }
    zb_validate_response_free(NULL);

    /* An initialiser's struct is freeable too. */
    ZBValidateResponse fresh = new_zb_validate_response();
    zb_validate_response_free(&fresh);
}

void test_small_response_types_free_present_and_missing(void)
{
    const char* bodies[] = {
        "{\"success\":true,\"message\":\"done\",\"file_name\":\"n.csv\",\"file_id\":\"id1\","
        "\"error_reason\":\"er\",\"upload_date\":\"d\",\"file_status\":\"Complete\","
        "\"complete_percentage\":\"100%\",\"file_phase_2_status\":\"p\",\"return_url\":\"u\","
        "\"found\":true,\"active_in_days\":\"365+\",\"error\":\"e\",\"email\":\"a@b.c\",\"score\":\"4\"}",
        "{\"file_status\":\"x\"}",
        "{\"message\":[\"a\",\"b\"],\"success\":false}",
    };
    for (size_t i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        json_object* j = parse_or_fail(bodies[i]);

        ZBSendFileResponse send = zb_send_file_response_from_json(j);
        ZBFileStatusResponse status = zb_file_status_response_from_json(j);
        ZBGetFileResponse get = zb_get_file_response_from_json(j);
        ZBDeleteFileResponse del = zb_delete_file_response_from_json(j);
        ZBActivityDataResponse activity = zb_activity_data_response_from_json(j);
        ZBScoreEmailResponse score = zb_score_email_response_from_json(j);
        ZBCreditsResponse credits = zb_credits_response_from_json(j);
        json_object_put(j);

        if (i == 0) {
            TEST_ASSERT_EQUAL_size_t(1, send.message.size);
            TEST_ASSERT_EQUAL_STRING("done", send.message.data[0]);
            TEST_ASSERT_EQUAL_STRING("n.csv", send.file_name);
            TEST_ASSERT_EQUAL_STRING("100%", status.complete_percentage);
            TEST_ASSERT_EQUAL_STRING("done", get.message);
            TEST_ASSERT_EQUAL_STRING("", get.local_file_path);
            TEST_ASSERT_EQUAL_STRING("id1", del.file_id);
            /* The live API caps the count. */
            TEST_ASSERT_EQUAL_INT(365, activity.active_in_days);
            TEST_ASSERT_EQUAL_STRING("365+", activity.active_in_days_text);
            char *printed = zb_activity_data_response_to_string(&activity);
            TEST_ASSERT_NOT_NULL(strstr(printed, "active_in_days_text='365+'"));
            free(printed);
            ZBActivityDataResponse by_position = {true, 365, "e"};
            TEST_ASSERT_EQUAL_INT(0, compare_zb_activity_data_response(&activity, &by_position));
            printed = zb_activity_data_response_to_string(&by_position);
            TEST_ASSERT_NOT_NULL(strstr(printed, "active_in_days_text=''"));
            free(printed);
            TEST_ASSERT_EQUAL_STRING("a@b.c", score.email);
        } else {
            TEST_ASSERT_EQUAL_STRING("", send.file_id);
            TEST_ASSERT_EQUAL_STRING("", del.file_name);
            TEST_ASSERT_EQUAL_STRING("", score.email);
            TEST_ASSERT_EQUAL_INT(-1, activity.active_in_days);
            TEST_ASSERT_EQUAL_STRING("", activity.active_in_days_text);
        }

        zb_send_file_response_free(&send);
        zb_file_status_response_free(&status);
        zb_get_file_response_free(&get);
        zb_delete_file_response_free(&del);
        zb_activity_data_response_free(&activity);
        zb_score_email_response_free(&score);
        zb_credits_response_free(&credits);
        TEST_ASSERT_NULL(send.file_name);
        TEST_ASSERT_EQUAL_size_t(0, send.message.size);
        TEST_ASSERT_NULL(status.message);
        TEST_ASSERT_NULL(get.local_file_path);
        TEST_ASSERT_NULL(del.file_id);
        TEST_ASSERT_NULL(activity.error);
        TEST_ASSERT_NULL(activity.active_in_days_text);
        TEST_ASSERT_NULL(score.email);

        /* Twice is fine. */
        zb_send_file_response_free(&send);
        zb_file_status_response_free(&status);
        zb_get_file_response_free(&get);
        zb_delete_file_response_free(&del);
        zb_activity_data_response_free(&activity);
        zb_score_email_response_free(&score);
    }

    ZBSendFileResponse send0 = new_zb_send_file_response();
    ZBFileStatusResponse status0 = new_zb_file_status_response();
    ZBGetFileResponse get0 = new_zb_get_file_response();
    ZBDeleteFileResponse del0 = new_zb_delete_file_response();
    ZBActivityDataResponse activity0 = new_zb_activity_data_response();
    ZBScoreEmailResponse score0 = new_zb_score_email_response();
    zb_send_file_response_free(&send0);
    zb_file_status_response_free(&status0);
    zb_get_file_response_free(&get0);
    zb_delete_file_response_free(&del0);
    zb_activity_data_response_free(&activity0);
    zb_score_email_response_free(&score0);
    zb_send_file_response_free(NULL);
    zb_file_status_response_free(NULL);
    zb_get_file_response_free(NULL);
    zb_delete_file_response_free(NULL);
    zb_activity_data_response_free(NULL);
    zb_score_email_response_free(NULL);
    zb_credits_response_free(NULL);
}

void test_api_usage_and_error_response_free(void)
{
    json_object* j = parse_or_fail("{\"total\":5,\"status_valid\":3,\"start_date\":\"1/1/2025\","
                                   "\"end_date\":\"2/1/2025\",\"error\":\"oops\"}");
    ZBGetApiUsageResponse usage = zb_get_api_usage_response_from_json(j);
    json_object_put(j);
    TEST_ASSERT_EQUAL_INT(5, usage.total);
    TEST_ASSERT_EQUAL_STRING("1/1/2025", usage.start_date);
    zb_get_api_usage_response_free(&usage);
    TEST_ASSERT_NULL(usage.start_date);
    zb_get_api_usage_response_free(&usage);

    j = parse_or_fail("{}");
    ZBGetApiUsageResponse empty = zb_get_api_usage_response_from_json(j);
    json_object_put(j);
    TEST_ASSERT_EQUAL_STRING("", empty.error);
    zb_get_api_usage_response_free(&empty);
    ZBGetApiUsageResponse fresh = new_zb_get_api_usage_response();
    zb_get_api_usage_response_free(&fresh);
    zb_get_api_usage_response_free(NULL);

    ZBErrorResponse err = parse_error_with_status("{\"error\":\"bad\",\"message\":[\"m1\",\"m2\"]}", 400);
    TEST_ASSERT_EQUAL_size_t(3, err.errors.size);
    zb_error_response_free(&err);
    TEST_ASSERT_EQUAL_size_t(0, err.errors.size);
    zb_error_response_free(&err);
    ZBErrorResponse blank = new_zb_error_response();
    zb_error_response_free(&blank);
    zb_error_response_free(NULL);
}

void test_validate_batch_parse_and_free(void)
{
    json_object* j = parse_or_fail(
        "{\"email_batch\":[{\"address\":\"a@b.c\",\"status\":\"valid\",\"firstname\":\"f\"},"
        "{\"address\":\"d@e.f\",\"status\":\"invalid\"},{}],"
        "\"errors\":[{\"error\":\"bad\",\"email_address\":\"x\"},{\"error\":\"worse\"},{}]}");
    ZBValidateBatchResponse batch = zb_validate_batch_response_from_json(j);
    json_object_put(j);
    TEST_ASSERT_EQUAL_size_t(3, batch.email_batch.size);
    TEST_ASSERT_EQUAL_size_t(3, batch.errors.size);
    TEST_ASSERT_EQUAL_STRING("f", batch.email_batch.data[0].first_name);
    TEST_ASSERT_EQUAL_STRING("", batch.email_batch.data[1].first_name);
    TEST_ASSERT_EQUAL_STRING("bad", batch.errors.data[0].error);
    TEST_ASSERT_EQUAL_STRING("", batch.errors.data[1].email_address);
    zb_validate_batch_response_free(&batch);
    TEST_ASSERT_EQUAL_size_t(0, batch.email_batch.size);
    TEST_ASSERT_NULL(batch.errors.data);
    zb_validate_batch_response_free(&batch);
    zb_validate_batch_response_free(NULL);

    j = parse_or_fail("{\"error\":\"e\",\"email_address\":\"a@b.c\"}");
    ZBValidateError one = zb_validate_error_from_json(j);
    json_object_put(j);
    TEST_ASSERT_EQUAL_STRING("e", one.error);
    zb_validate_error_free(&one);
    TEST_ASSERT_NULL(one.error);
    zb_validate_error_free(&one);
    j = parse_or_fail("{}");
    ZBValidateError none = zb_validate_error_from_json(j);
    json_object_put(j);
    TEST_ASSERT_EQUAL_STRING("", none.email_address);
    zb_validate_error_free(&none);
    ZBValidateError fresh = new_zb_validate_error();
    zb_validate_error_free(&fresh);
    zb_validate_error_free(NULL);
}

void test_internal_json_getters_match_get_json_value(void)
{
    json_object* j = parse_or_fail("{\"b\":true,\"i\":7,\"s\":\"x\",\"a\":[\"p\",1,\"q\"],\"n\":null}");
    zb_shape_reset();
    TEST_ASSERT_TRUE(zb_json_get_bool(j, "b", false));
    TEST_ASSERT_EQUAL_INT(7, zb_json_get_int(j, "i", 0));
    TEST_ASSERT_NULL(zb_shape_error_field());
    TEST_ASSERT_EQUAL_INT(9, zb_json_get_int(j, "missing", 9));
    TEST_ASSERT_EQUAL_INT(9, zb_json_get_int(j, "n", 9));
    TEST_ASSERT_NULL(zb_shape_error_field());
    TEST_ASSERT_EQUAL_INT(9, zb_json_get_int(j, "s", 9));  /* wrong type: default + shape error */
    TEST_ASSERT_EQUAL_STRING("s", zb_shape_error_field());
    zb_shape_reset();
    TEST_ASSERT_TRUE(zb_json_get_bool(j, "i", true));
    TEST_ASSERT_EQUAL_STRING("i", zb_shape_error_field());
    zb_shape_reset();
    StringVector v = zb_json_get_string_vector(j, "a");  /* the non-string item is skipped */
    TEST_ASSERT_EQUAL_size_t(2, v.size);
    TEST_ASSERT_EQUAL_STRING("q", v.data[1]);
    TEST_ASSERT_EQUAL_STRING("a", zb_shape_error_field());
    string_vector_free(&v);
    zb_shape_reset();
    v = zb_json_get_string_vector(j, "s");
    TEST_ASSERT_EQUAL_size_t(0, v.size);
    TEST_ASSERT_EQUAL_STRING("s", zb_shape_error_field());
    zb_shape_reset();
    json_object_put(j);
}


int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_sub_status_ai_agent_mailbox);
    RUN_TEST(test_sub_status_ai_agent_mailbox_parsed_from_response);
    RUN_TEST(test_sub_status_unknown_falls_back_to_none);
    RUN_TEST(test_validate_response_reads_domain_info);
    RUN_TEST(test_validate_response_reads_domain_detected_services);
    RUN_TEST(test_validate_response_rejects_wrong_domain_detected_services_types);
    RUN_TEST(test_validate_batch_deep_copies_domain_detected_services);
    RUN_TEST(test_validate_response_to_string_includes_every_field);
    RUN_TEST(test_validate_response_reads_greylist_message);
    RUN_TEST(test_validate_batch_copies_domain_info_and_message);
    RUN_TEST(test_get_credits_invalid);
    RUN_TEST(test_get_credits_valid);
    RUN_TEST(test_get_api_usage_invalid);
    RUN_TEST(test_get_api_usage_valid);
    RUN_TEST(test_get_api_usage_response_parse_and_compare);
    RUN_TEST(test_validate_email_invalid);
    RUN_TEST(test_validate_email_valid);
    RUN_TEST(test_validate_email_with_options_query_params);
    RUN_TEST(test_validate_email_with_options_post_form);
    RUN_TEST(test_validate_email_batch_invalid);
    RUN_TEST(test_validate_email_batch_uses_api_url);
    RUN_TEST(test_validate_email_batch_with_options_body);
    RUN_TEST(test_validate_email_batch_valid);
    RUN_TEST(test_send_file_invalid);
    RUN_TEST(test_send_file_valid);
    RUN_TEST(test_file_status_invalid);
    RUN_TEST(test_file_status_valid);
    RUN_TEST(test_get_file_invalid);
    RUN_TEST(test_get_file_valid);
    RUN_TEST(test_get_file_json_error_http_200);
    RUN_TEST(test_get_file_json_indicates_helper);
    RUN_TEST(test_get_file_with_options_validation);
    RUN_TEST(test_delete_file_invalid);
    RUN_TEST(test_delete_file_valid);
    RUN_TEST(test_scoring_send_file_invalid);
    RUN_TEST(test_scoring_send_file_valid);
    RUN_TEST(test_scoring_file_status_invalid);
    RUN_TEST(test_scoring_file_status_valid);
    RUN_TEST(test_scoring_get_file_invalid);
    RUN_TEST(test_scoring_get_file_valid);
    RUN_TEST(test_scoring_delete_file_invalid);
    RUN_TEST(test_scoring_delete_file_valid);
    RUN_TEST(test_score_email_valid);
    RUN_TEST(test_score_email_post_valid);
    RUN_TEST(test_validate_s3_file_valid);
    RUN_TEST(test_list_s3_files_valid);
    RUN_TEST(test_find_email_status_invalid_payload);
    RUN_TEST(test_find_email_status_valid_payload);
    RUN_TEST(test_search_domain_status_invalid_payload);
    RUN_TEST(test_search_domain_status_valid_payload);
    RUN_TEST(test_search_domain_status_serialize_functions);
    RUN_TEST(test_validate_response_free_present_and_missing);
    RUN_TEST(test_small_response_types_free_present_and_missing);
    RUN_TEST(test_api_usage_and_error_response_free);
    RUN_TEST(test_validate_batch_parse_and_free);
    RUN_TEST(test_internal_json_getters_match_get_json_value);

    offline_run_tests();
    warmup_run_tests();

    return UNITY_END();
}