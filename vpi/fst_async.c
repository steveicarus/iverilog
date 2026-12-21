/*
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2, or (at your option) any later
 * version. This program is distributed WITHOUT ANY WARRANTY; without even
 * the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU General Public License for more details.
 */
# include "config.h"
# include "fst_async.h"
# include <assert.h>
# include <stdlib.h>
# include <string.h>
# include <stdio.h>

# ifdef HAVE_LIBPTHREAD
# include <pthread.h>
# ifndef __MINGW32__
# include <signal.h>
# endif

# define BATCH_COUNT 2

struct batch {
      unsigned char*data;
      size_t used;
};

# endif

struct fst_async {
      fstWriterContext*file;
# ifdef HAVE_LIBPTHREAD
      pthread_t thread;
      pthread_mutex_t mutex;
      pthread_cond_t ready, done;
      struct batch batches[BATCH_COUNT];
      unsigned put, get, pending; /* pending includes the batch being processed. */
      int stop;
      /* Producer-only state. */
      int queued, flush_requested;
      size_t used, capacity;
      uint32_t*lengths;
# endif
};

# ifdef HAVE_LIBPTHREAD
# define BATCH_SIZE (32 * 1024 * 1024)
# define RECORD_ALIGNMENT 8

enum command { VALUE, TIME, ACTIVE, FLUSH };
struct record {
      uint64_t argument;
      fstHandle handle;
      uint32_t length;
      enum command command;
};

/* Keep double payloads aligned on 32-bit hosts too. */
# define RECORD_HEADER_SIZE ((sizeof(struct record) + RECORD_ALIGNMENT - 1) \
			    & ~(size_t)(RECORD_ALIGNMENT - 1))

static size_t record_size(uint32_t length)
{
      return (RECORD_HEADER_SIZE + (size_t)length + RECORD_ALIGNMENT - 1)
	     & ~(size_t)(RECORD_ALIGNMENT - 1);
}

static void process_batch(fstWriterContext*file, const struct batch*batch)
{
      size_t offset = 0;
      while (offset < batch->used) {
	    const struct record*record = (const void*)(batch->data + offset);
	    switch (record->command) {
		case VALUE:
		  fstWriterEmitValueChange(file, record->handle,
			(const unsigned char*)record + RECORD_HEADER_SIZE);
		  break;
		case TIME:
		  fstWriterEmitTimeChange(file, record->argument);
		  break;
		case ACTIVE:
		  fstWriterEmitDumpActive(file, record->argument);
		  break;
		case FLUSH:
		  fstWriterFlushContext(file);
		  break;
	    }
	    offset += record_size(record->length);
      }
}

static void*worker(void*argument)
{
      fst_async*writer = argument;
      pthread_mutex_lock(&writer->mutex);
      for (;;) {
	    while (!writer->pending && !writer->stop)
		  pthread_cond_wait(&writer->ready, &writer->mutex);
	    if (!writer->pending && writer->stop) break;
	    pthread_mutex_unlock(&writer->mutex);
	    process_batch(writer->file, &writer->batches[writer->get]);
	    pthread_mutex_lock(&writer->mutex);
	    writer->get = (writer->get + 1) % BATCH_COUNT;
	    writer->pending--;
	    pthread_cond_broadcast(&writer->done);
      }
      pthread_mutex_unlock(&writer->mutex);
      return NULL;
}

fst_async*fst_async_create(fstWriterContext*file)
{
      fst_async*writer = calloc(1, sizeof(*writer));
      int status;
# ifndef __MINGW32__
      sigset_t block, previous;
# endif
      if (!writer) return NULL;
      writer->file = file;
      writer->batches[0].data = malloc(BATCH_SIZE);
      writer->batches[1].data = malloc(BATCH_SIZE);
      if (!writer->batches[0].data || !writer->batches[1].data) goto fail;
      if (pthread_mutex_init(&writer->mutex, NULL)) goto fail;
      if (pthread_cond_init(&writer->ready, NULL)) goto fail_mutex;
      if (pthread_cond_init(&writer->done, NULL)) goto fail_ready;
# ifndef __MINGW32__
      /* Keep VVP control signals on the simulation thread. */
      sigemptyset(&block);
      sigaddset(&block, SIGINT);
      sigaddset(&block, SIGTERM);
      sigaddset(&block, SIGHUP);
      if (pthread_sigmask(SIG_BLOCK, &block, &previous)) goto fail_done;
# endif
      status = pthread_create(&writer->thread, NULL, worker, writer);
# ifndef __MINGW32__
      if (pthread_sigmask(SIG_SETMASK, &previous, NULL)) {
	    fprintf(stderr, "FST Error: could not restore signal mask.\n");
	    abort();
      }
# endif
      if (status) goto fail_done;
      return writer;

fail_done:
      pthread_cond_destroy(&writer->done);
fail_ready:
      pthread_cond_destroy(&writer->ready);
fail_mutex:
      pthread_mutex_destroy(&writer->mutex);
fail:
      free(writer->batches[0].data);
      free(writer->batches[1].data);
      free(writer);
      return NULL;
}

static void submit(fst_async*writer)
{
      if (!writer->used) return;
      pthread_mutex_lock(&writer->mutex);
      writer->batches[writer->put].used = writer->used;
      writer->pending++;
      writer->put = (writer->put + 1) % BATCH_COUNT;
      writer->used = 0;
      pthread_cond_signal(&writer->ready);
      /* Wait until the next producer buffer is free. */
      while (writer->pending == BATCH_COUNT)
	    pthread_cond_wait(&writer->done, &writer->mutex);
      pthread_mutex_unlock(&writer->mutex);
}

void fst_async_drain(fst_async*writer)
{
      if (!writer) return;
      submit(writer);
      pthread_mutex_lock(&writer->mutex);
      while (writer->pending)
	    pthread_cond_wait(&writer->done, &writer->mutex);
      pthread_mutex_unlock(&writer->mutex);
      writer->queued = 0;
      writer->flush_requested = 0;
}

int fst_async_register(fst_async*writer, fstHandle handle, uint32_t length)
{
      size_t capacity = writer->capacity;
      size_t needed = (size_t)handle + 1;
      uint32_t*lengths;
      if (!handle || !length || needed <= handle || needed > SIZE_MAX / sizeof(*lengths))
	    return 0;
      if (handle >= capacity) {
	    capacity = capacity ? capacity : 256;
	    while (capacity <= handle) {
		  if (capacity > SIZE_MAX / sizeof(*lengths) / 2) {
			capacity = needed;
			break;
		  }
		  capacity *= 2;
	    }
	    lengths = realloc(writer->lengths, capacity * sizeof(*lengths));
	    if (!lengths) return 0;
	    writer->lengths = lengths;
	    writer->capacity = capacity;
      }
      writer->lengths[handle] = length;
      return 1;
}

static struct record*append(fst_async*writer, enum command command,
			     fstHandle handle, uint32_t length, uint64_t argument)
{
      size_t size = record_size(length);
      struct record*record;
      assert(size <= BATCH_SIZE);
      if (writer->used + size > BATCH_SIZE) submit(writer);
      record = (void*)(writer->batches[writer->put].data + writer->used);
      record->command = command;
      record->handle = handle;
      record->length = length;
      record->argument = argument;
      writer->used += size;
      return record;
}

void fst_async_destroy(fst_async*writer)
{
      if (!writer) return;
      fst_async_drain(writer);
      pthread_mutex_lock(&writer->mutex);
      writer->stop = 1;
      pthread_cond_signal(&writer->ready);
      pthread_mutex_unlock(&writer->mutex);
      if (pthread_join(writer->thread, NULL)) {
	    fprintf(stderr, "FST Error: could not join background writer.\n");
	    abort(); /* Closing an unjoined context is unsafe. */
      }
      pthread_cond_destroy(&writer->done);
      pthread_cond_destroy(&writer->ready);
      pthread_mutex_destroy(&writer->mutex);
      free(writer->lengths);
      free(writer->batches[0].data);
      free(writer->batches[1].data);
      free(writer);
}

# else /* !HAVE_LIBPTHREAD */
fst_async*fst_async_create(fstWriterContext*file)
{
      (void)file;
      return NULL;
}

int fst_async_register(fst_async*writer, fstHandle handle, uint32_t length)
{
      (void)writer;
      (void)handle;
      (void)length;
      return 0;
}

void fst_async_drain(fst_async*writer)
{
      (void)writer;
}

void fst_async_destroy(fst_async*writer)
{
      (void)writer;
}
# endif

void fst_async_value(fst_async*writer, fstHandle handle, const void*value)
{
# ifdef HAVE_LIBPTHREAD
      if (writer->queued) {
	    assert(handle && handle < writer->capacity);
	    uint32_t length = writer->lengths[handle];
	    if (length <= BATCH_SIZE - RECORD_HEADER_SIZE - RECORD_ALIGNMENT) {
		  struct record*record = append(writer, VALUE, handle, length, 0);
		  memcpy((unsigned char*)record + RECORD_HEADER_SIZE, value, length);
		  return;
	    }
	    fst_async_drain(writer);
      }
# endif
      fstWriterEmitValueChange(writer->file, handle, value);
}

void fst_async_time(fst_async*writer, uint64_t time)
{
# ifdef HAVE_LIBPTHREAD
      if (writer->queued) {
	    int idle;
	    pthread_mutex_lock(&writer->mutex);
	    idle = !writer->pending;
	    pthread_mutex_unlock(&writer->mutex);
	    if (idle) fst_async_drain(writer);
      }
      if (writer->queued || fstWriterGetFlushContextPending(writer->file)) {
	    append(writer, TIME, 0, 0, time);
	    if (!writer->queued || writer->flush_requested) {
		  /* Publish a block flush without waiting for more changes. */
		  writer->queued = 1;
		  writer->flush_requested = 0;
		  submit(writer);
	    }
	    return;
      }
# endif
      fstWriterEmitTimeChange(writer->file, time);
}

void fst_async_active(fst_async*writer, int active)
{
# ifdef HAVE_LIBPTHREAD
      if (writer->queued) {
	    append(writer, ACTIVE, 0, 0, active != 0);
	    return;
      }
# endif
      fstWriterEmitDumpActive(writer->file, active);
}

void fst_async_flush(fst_async*writer)
{
# ifdef HAVE_LIBPTHREAD
      if (writer->queued) {
	    append(writer, FLUSH, 0, 0, 0);
	    writer->flush_requested = 1;
	    return;
      }
# endif
      fstWriterFlushContext(writer->file);
}
