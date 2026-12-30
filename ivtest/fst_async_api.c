/* Test the Icarus adapter with real FST files and adapter-only fault hooks. */
# include <config.h>
# include <assert.h>
# include <errno.h>
# include <stdlib.h>
# include <string.h>
# include <pthread.h>
# ifndef __MINGW32__
# include <signal.h>
# endif
# include "fstapi.h"

static int allocation = -1, fail_thread;
static pthread_t producer;
static int fail_alloc(void)
{
      if (allocation < 0) return 0;
      return allocation-- == 0;
}
static void*test_malloc(size_t size)
{
      return fail_alloc() ? NULL : malloc(size);
}
static void*test_calloc(size_t count, size_t size)
{
      return fail_alloc() ? NULL : calloc(count, size);
}
static void*test_realloc(void*ptr, size_t size)
{
      return fail_alloc() ? NULL : realloc(ptr, size);
}
static int test_create(pthread_t*thread, const pthread_attr_t*attr,
		       void*(*start)(void*), void*arg)
{
      return fail_thread ? EAGAIN : pthread_create(thread, attr, start, arg);
}
/* Hold the first flush TIME until the producer fills both buffers. */
static pthread_mutex_t gate_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gate_cond = PTHREAD_COND_INITIALIZER;
static int hold_worker, entered, released, observed_full;
static void test_time(fstWriterContext*file, uint64_t time)
{
# ifndef __MINGW32__
      if (!pthread_equal(pthread_self(), producer)) {
	    sigset_t mask;
	    assert(!pthread_sigmask(SIG_BLOCK, NULL, &mask));
	    assert(sigismember(&mask, SIGINT) == 1);
	    assert(sigismember(&mask, SIGTERM) == 1);
	    assert(sigismember(&mask, SIGHUP) == 1);
      }
# endif
      if (hold_worker && time == 3) {
	    pthread_mutex_lock(&gate_mutex);
	    entered = 1;
	    pthread_cond_broadcast(&gate_cond);
	    while (!released) pthread_cond_wait(&gate_cond, &gate_mutex);
	    pthread_mutex_unlock(&gate_mutex);
      }
      fstWriterEmitTimeChange(file, time);
}
# define fstWriterEmitTimeChange test_time
# define malloc test_malloc
# define calloc test_calloc
# define realloc test_realloc
# define pthread_create test_create
# include "../vpi/fst_async.c"
# undef malloc
# undef calloc
# undef realloc
# undef pthread_create
# undef fstWriterEmitTimeChange

static fstWriterContext*file;
static fst_async*async;
static void register_var(fstHandle handle, unsigned size)
{
      if (async && !fst_async_register(async, handle, size)) {
	    fst_async_destroy(async);
	    async = NULL;
      }
}
static void value(fstHandle handle, const void*data)
{
      if (async) fst_async_value(async, handle, data);
      else fstWriterEmitValueChange(file, handle, data);
}

static void*release_full_queue(void*unused)
{
      (void)unused;
      pthread_mutex_lock(&async->mutex);
      while (async->pending != BATCH_COUNT)
	    pthread_cond_wait(&async->ready, &async->mutex);
      observed_full = 1;
      pthread_mutex_unlock(&async->mutex);
      pthread_mutex_lock(&gate_mutex);
      released = 1;
      pthread_cond_broadcast(&gate_cond);
      pthread_mutex_unlock(&gate_mutex);
      return NULL;
}

/* Exercise each ownership boundary independently of worker scheduling. */
static void handoff(fstHandle handle, int stress, fstHandle wide,
		    char*big, int flush_mode)
{
      char bits[65];
      pthread_t controller;
      memset(bits, '0', sizeof(bits));
      if (async) fst_async_time(async, 0);
      else fstWriterEmitTimeChange(file, 0);
      value(handle, bits);
      /* libfst accepts explicit flushes only after two time changes. */
      for (unsigned t = 1; t <= 2; t++) {
	    if (async) fst_async_time(async, t);
	    else fstWriterEmitTimeChange(file, t);
	    memset(bits, t == 1 ? '1' : '0', sizeof(bits));
	    value(handle, bits);
      }
      if (async) {
	    assert(!async->queued && !async->used);
	    fst_async_flush(async);
	    assert(fstWriterGetFlushContextPending(file));
	    hold_worker = stress || wide || flush_mode;
	    fst_async_time(async, 3);
	    assert(async->queued);
	    if (stress || wide || flush_mode) {
		  pthread_mutex_lock(&gate_mutex);
		  while (!entered) pthread_cond_wait(&gate_cond, &gate_mutex);
		  pthread_mutex_unlock(&gate_mutex);
		  assert(!pthread_create(&controller, NULL, release_full_queue, NULL));
	    }
      } else {
	    fstWriterFlushContext(file);
	    fstWriterEmitTimeChange(file, 3);
      }
      memset(bits, '1', sizeof(bits));
      value(handle, bits);
      memset(bits, '?', sizeof(bits));
      if (flush_mode) {
	    if (async) {
		  fst_async_time(async, 4);
		  fst_async_flush(async);
		  if (flush_mode == 2) {
			submit(async);
			assert(async->flush_requested);
		  }
		  fst_async_time(async, 5);
		  assert(!async->used);
		  assert(!pthread_join(controller, NULL));
		  assert(observed_full);
		  fst_async_drain(async);
	    } else {
		  fstWriterEmitTimeChange(file, 4);
		  fstWriterFlushContext(file);
		  assert(fstWriterGetFlushContextPending(file));
		  fstWriterEmitTimeChange(file, 5);
	    }
	    assert(!fstWriterGetFlushContextPending(file));
	    return;
      }
      if (wide) {
	    /* The partial value makes drain publish a second batch. */
	    if (async) assert(async->queued && async->used);
	    memset(big, '1', BATCH_SIZE + 1);
	    value(wide, big);
	    memset(big, '?', BATCH_SIZE + 1);
	    if (async) {
		  assert(!pthread_join(controller, NULL));
		  assert(observed_full);
		  assert(!async->queued && !async->pending && !async->used);
	    }
	    return;
      }
      if (stress) {
	    /* Fill both batches before a time boundary reclaims the context. */
	    size_t count = 3 * (BATCH_SIZE / record_size(sizeof(bits))) + 1;
	    for (size_t i = 0; i < count; i++) {
		  memset(bits, i % 2 ? '0' : '1', sizeof(bits));
		  value(handle, bits);
		  memset(bits, '?', sizeof(bits));
	    }
      }
      if (async) {
	    if (stress) {
		  assert(!pthread_join(controller, NULL));
		  assert(observed_full);
	    }
	    assert(async->used); /* A copied value remains in the partial batch. */
	    fst_async_active(async, 0);
	    fst_async_active(async, 1);
	    /* TIME must finish before the partial batch is replayed. */
	    pthread_mutex_lock(&async->mutex);
	    while (async->pending)
		  pthread_cond_wait(&async->done, &async->mutex);
	    pthread_mutex_unlock(&async->mutex);
	    fst_async_time(async, 4);
	    assert(!async->queued && !async->used);
      } else {
	    fstWriterEmitDumpActive(file, 0);
	    fstWriterEmitDumpActive(file, 1);
	    fstWriterEmitTimeChange(file, 4);
      }
      memset(bits, 'x', sizeof(bits));
      value(handle, bits);
      if (async) {
	    fst_async_flush(async);
	    fst_async_time(async, 5);
	    assert(async->queued);
	    fst_async_flush(async); /* Ordered flush while worker owns context. */
	    fst_async_drain(async);
	    assert(!async->queued && !async->used && !async->pending);
      } else {
	    fstWriterFlushContext(file);
	    fstWriterEmitTimeChange(file, 5);
	    fstWriterFlushContext(file);
      }
      fstWriterSetDate(file, "after handoff");
      memset(bits, 'z', sizeof(bits));
      value(handle, bits);
}

int main(int argc, char**argv)
{
      assert(argc == 3);
      producer = pthread_self();
      int serial = strcmp(argv[1], "serial") == 0;
      int large = strcmp(argv[2], "large") == 0;
      int oversize = strcmp(argv[2], "oversize") == 0;
      int empty = strcmp(argv[2], "empty") == 0;
      int late = strcmp(argv[2], "late") == 0;
      file = fstWriterCreate("api.fst", 1);
      assert(file);
      fstWriterSetDate(file, "test date");
      fstWriterSetVersion(file, "Icarus adapter regression");
      fail_thread = strcmp(argv[1], "thread-fail") == 0;
      if (strncmp(argv[1], "alloc", 5) == 0) allocation = atoi(argv[1] + 5);
# ifndef __MINGW32__
      sigset_t extra, original, current;
      sigemptyset(&extra);
      sigaddset(&extra, SIGUSR1);
      assert(!pthread_sigmask(SIG_BLOCK, &extra, &original));
# endif
      async = serial ? NULL : fst_async_create(file);
# ifndef __MINGW32__
      assert(!pthread_sigmask(SIG_BLOCK, NULL, &current));
      assert(sigismember(&current, SIGUSR1) == 1);
      assert(sigismember(&current, SIGINT) == sigismember(&original, SIGINT));
      assert(sigismember(&current, SIGTERM) == sigismember(&original, SIGTERM));
      assert(sigismember(&current, SIGHUP) == sigismember(&original, SIGHUP));
      assert(!pthread_sigmask(SIG_SETMASK, &original, NULL));
# endif
      if (strcmp(argv[1], "async") == 0) assert(async);
      if (fail_thread || strncmp(argv[1], "alloc", 5) == 0) assert(!async);
      /* The next allocation is the width map, not a libfst allocation. */
      if (strcmp(argv[1], "map-fail") == 0) allocation = 0;
      fstHandle handles[64];
      for (unsigned i = 0; i < 64; i++) {
	    handles[i] = fstWriterCreateVar(file, FST_VT_VCD_REG,
					   FST_VD_IMPLICIT, 65, "value", 0);
	    register_var(handles[i], 65);
      }
      if (strcmp(argv[1], "map-fail") == 0) assert(!async);
      /* Aliases do not register a separate emitter. */
      fstHandle alias = fstWriterCreateVar(file, FST_VT_VCD_REG,
					  FST_VD_IMPLICIT, 65, "alias", handles[0]);
      assert(alias == handles[0]);
      fstHandle real = fstWriterCreateVar(file, FST_VT_VCD_REAL,
					 FST_VD_IMPLICIT, 64, "real", 0);
      register_var(real, sizeof(double));
      fstHandle event = fstWriterCreateVar(file, FST_VT_VCD_EVENT,
					  FST_VD_IMPLICIT, 1, "event", 0);
      register_var(event, 1);
      unsigned width = BATCH_SIZE + 1;
      char*big = large || oversize ? malloc(width) : NULL;
      fstHandle wide = 0;
      if (large || oversize) {
	    assert(big);
	    wide = fstWriterCreateVar(file, FST_VT_VCD_REG,
				      FST_VD_IMPLICIT, width, "wide", 0);
	    register_var(wide, width);
      }
      int stress = strcmp(argv[2], "stress") == 0;
      int flush_mode = strcmp(argv[2], "flush") == 0 ? 1 :
		       strcmp(argv[2], "flush-published") == 0 ? 2 : 0;
      int handoff_test = strcmp(argv[2], "handoff") == 0 || stress ||
			 oversize || flush_mode;
      if (handoff_test)
	    handoff(handles[0], stress, oversize ? wide : 0, big, flush_mode);
      for (unsigned t = 0; t < (empty || handoff_test ? 0 : 4096); t++) {
	    if (async) fst_async_time(async, t);
	    else fstWriterEmitTimeChange(file, t);
	    char bits[65];
	    for (unsigned i = 0; i < 64; i++) {
		  for (unsigned b = 0; b < 65; b++)
			bits[b] = "01xz"[(t + i + b / 7) % 4];
		  value(handles[i], bits);
		  memset(bits, '?', sizeof(bits)); /* Borrowed memory must not escape. */
	    }
	    double number = (double)t * 0.25 - 100.0;
	    value(real, &number);
	    number = -9999.0;
	    value(event, "1");
	    if (large && t % 1024 == 0) {
		  memset(big, t % 2048 ? '1' : '0', width);
		  value(wide, big);
		  memset(big, '?', width);
	    }
	    if (t % 17 == 0) {
		  if (async) fst_async_flush(async);
		  else fstWriterFlushContext(file);
	    }
	    if (strcmp(argv[2], "control") == 0 && t % 17 == 3) {
		  fst_async_drain(async); /* Required even for zero/negative limits. */
		  fstWriterSetDumpSizeLimit(file, t % 2 ? 0 : UINT64_MAX);
	    }
	    if (late && t == 2000) {
		  fst_async_drain(async);
		  fstWriterSetDate(file, "changed date");
		  if (strcmp(argv[1], "late-map-fail") == 0) allocation = 0;
		  /* New non-alias handles grow both the library and adapter maps. */
		  for (unsigned i = 0; i < 300; i++) {
			fstHandle h = fstWriterCreateVar(file, FST_VT_VCD_REG,
							FST_VD_IMPLICIT, 8, "late", 0);
			register_var(h, 8);
		  }
		  if (strcmp(argv[1], "late-map-fail") == 0) assert(!async);
	    }
      }
      fst_async_drain(async);
      assert(fstWriterGetFseekFailed(file) == 0);
      fst_async_destroy(async);
      fstWriterClose(file);
      free(big);
      puts("PASS: adapter ownership, copied values, backpressure and close");
      return 0;
}
