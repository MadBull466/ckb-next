#ifndef CKB_TEST_COMMON_H
#define CKB_TEST_COMMON_H

// Minimal assertion helpers for the daemon's C unit tests. Each failed check is
// reported with its location; the test program returns non-zero if any failed.
//
// Conventions (see tests/README.md):
//   RUN_TEST(fn)            a plain test: every check must pass.
//   RUN_CHARACTERIZATION(fn) the expected values describe what the code does today and
//                           were not confirmed by a specification or on hardware. Listed
//                           as "needs review" in tests/README.md.
//   RUN_KNOWN_ISSUE(fn, why, defect_check)
//                           the test describes the INTENDED behaviour and is expected to
//                           fail because of a suspected defect. The program stays green
//                           while it fails; if it starts passing, that is reported as a
//                           failure ("fixed? remove the marker"). Its first failing check
//                           must be the defect check: defect_check is a piece of that
//                           check's text, and any other first failure fails the run.
//                           Fake violations are never part of a known issue: they always
//                           fail the run, also inside a known-issue test.
//
// After every test the file's fake checker (test_after_each, if set) runs, so a strict
// fake that saw a call the real code must not make fails the test that made it.

#include <stdio.h>
#include <string.h>

// Failure messages are deliberately cut to their buffers
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wformat-truncation"
#endif

static int test_failures = 0;
static int test_checks = 0;
static int test_violations = 0;
static int test_in_known_issue = 0;
static char test_first_failure[256];
static void (*test_after_each)(void) = 0;

static inline void test_report(const char* file, int line, const char* text, int violation){
    test_failures++;
    if(violation){
        test_violations++;
        fprintf(stderr, "FAIL (fake violation) %s:%d: %s\n", file, line, text);
        return;
    }
    if(!test_first_failure[0])
        snprintf(test_first_failure, sizeof(test_first_failure), "%s:%d: %s", file, line, text);
    if(!test_in_known_issue)
        fprintf(stderr, "FAIL %s:%d: %s\n", file, line, text);
}

static inline void test_report_failure(const char* file, int line, const char* text){
    test_report(file, line, text, 0);
}

#define CHECK(cond) do { \
    test_checks++; \
    if(!(cond)) \
        test_report_failure(__FILE__, __LINE__, #cond); \
} while(0)

#define CHECK_INT(actual, expected) do { \
    long long a_ = (long long)(actual), e_ = (long long)(expected); \
    test_checks++; \
    if(a_ != e_){ \
        char msg_[200]; \
        snprintf(msg_, sizeof(msg_), "%s == %lld, expected %lld", #actual, a_, e_); \
        test_report_failure(__FILE__, __LINE__, msg_); \
    } \
} while(0)

#define CHECK_STR(actual, expected) do { \
    const char* a_ = (actual); const char* e_ = (expected); \
    test_checks++; \
    if(strcmp(a_, e_)){ \
        char msg_[240]; \
        snprintf(msg_, sizeof(msg_), "%s == \"%s\", expected \"%s\"", #actual, a_, e_); \
        test_report_failure(__FILE__, __LINE__, msg_); \
    } \
} while(0)

// Records a call a strict fake must reject (the real hardware or code would not accept it)
#define FAKE_VIOLATION(...) do { \
    char msg_[200]; \
    snprintf(msg_, sizeof(msg_), __VA_ARGS__); \
    test_report(__FILE__, __LINE__, msg_, 1); \
} while(0)

#define TEST_RUN_BODY_(fn) do { \
    test_first_failure[0] = 0; \
    fn(); \
    if(test_after_each) \
        test_after_each(); \
} while(0)

#define RUN_TEST(fn) do { \
    int before_ = test_failures; \
    TEST_RUN_BODY_(fn); \
    printf("%s %s\n", test_failures == before_ ? "PASS" : "FAIL", #fn); \
} while(0)

#define RUN_CHARACTERIZATION(fn) do { \
    int before_ = test_failures; \
    TEST_RUN_BODY_(fn); \
    printf("%s characterization: %s\n", test_failures == before_ ? "PASS" : "FAIL", #fn); \
} while(0)

#define RUN_KNOWN_ISSUE(fn, why, defect_check) do { \
    int before_ = test_failures, violations_before_ = test_violations; \
    test_in_known_issue = 1; \
    TEST_RUN_BODY_(fn); \
    test_in_known_issue = 0; \
    int violations_ = test_violations - violations_before_; \
    int checks_failed_ = test_failures - before_ - violations_; \
    test_failures = before_ + violations_; \
    if(checks_failed_ == 0){ \
        test_failures++; \
        printf("FAIL %s: KNOWN ISSUE no longer fails (fixed? remove the marker): %s\n", #fn, why); \
    } else if(!strstr(test_first_failure, defect_check)){ \
        test_failures++; \
        printf("FAIL %s: KNOWN ISSUE failed first at another check: %s (expected the check \"%s\")\n", \
               #fn, test_first_failure, defect_check); \
    } else { \
        printf("%s %s: %s\n    defect check: %s\n", violations_ ? "FAIL" : "KNOWN ISSUE", #fn, why, test_first_failure); \
    } \
} while(0)

#define TEST_SUMMARY() ( \
    printf("%d checks, %d failed\n", test_checks, test_failures), \
    test_failures ? 1 : 0)

#endif
