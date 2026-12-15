/* One parked callback at a time. Timeouts turn a lock held across arbitrary
 * guest code into a test failure. No pthread barriers or unnamed semaphores
 * are required on macOS. */
#ifdef _WIN32
typedef HANDLE test_thread;
#define THREAD_ENTRY DWORD WINAPI
static HANDLE entered, resume;
static void park_callback(void) {
    CHECK(SetEvent(entered));
    CHECK(WaitForSingleObject(resume, 15000) == WAIT_OBJECT_0);
}
static test_thread start_call(LPTHREAD_START_ROUTINE fn, void *arg) {
    entered = CreateEvent(NULL, FALSE, FALSE, NULL);
    resume = CreateEvent(NULL, FALSE, FALSE, NULL);
    CHECK(entered && resume);
    HANDLE t = CreateThread(NULL, 0, fn, arg, 0, NULL);
    CHECK(t && WaitForSingleObject(entered, 15000) == WAIT_OBJECT_0);
    return t;
}
static void release_call(void) {
    CHECK(SetEvent(resume));
}
static void join_call(test_thread t) {
    CHECK(WaitForSingleObject(t, 15000) == WAIT_OBJECT_0);
    CHECK(CloseHandle(t) && CloseHandle(resume) && CloseHandle(entered));
}
#else
#include <pthread.h>
#include <unistd.h>
typedef pthread_t test_thread;
#define THREAD_ENTRY void *
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int phase;
static void park_callback(void) {
    CHECK(!pthread_mutex_lock(&lock));
    phase = 1;
    CHECK(!pthread_cond_signal(&changed));
    while (phase == 1) CHECK(!pthread_cond_wait(&changed, &lock));
    CHECK(!pthread_mutex_unlock(&lock));
}
static test_thread start_call(void *(*fn)(void *), void *arg) {
    pthread_t t;
    alarm(30);
    phase = 0;
    CHECK(!pthread_mutex_lock(&lock));
    CHECK(!pthread_create(&t, NULL, fn, arg));
    while (!phase) CHECK(!pthread_cond_wait(&changed, &lock));
    CHECK(!pthread_mutex_unlock(&lock));
    return t;
}
static void release_call(void) {
    CHECK(!pthread_mutex_lock(&lock));
    phase = 2;
    CHECK(!pthread_cond_signal(&changed));
    CHECK(!pthread_mutex_unlock(&lock));
}
static void join_call(test_thread t) {
    CHECK(!pthread_join(t, NULL));
    alarm(0);
}
#endif
