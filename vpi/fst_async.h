/*
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2, or (at your option) any later
 * version. This program is distributed WITHOUT ANY WARRANTY; without even
 * the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 * PURPOSE. See the GNU General Public License for more details.
 */
# ifndef IVL_FST_ASYNC_H
# define IVL_FST_ASYNC_H

# include "fstapi.h"

typedef struct fst_async fst_async;

/* One producer; only the current owner may use the FST context. */
fst_async*fst_async_create(fstWriterContext*file);
int fst_async_register(fst_async*writer, fstHandle handle, uint32_t length);
void fst_async_value(fst_async*writer, fstHandle handle, const void*value);
void fst_async_time(fst_async*writer, uint64_t time);
void fst_async_active(fst_async*writer, int active);
void fst_async_flush(fst_async*writer);
/* Drain queued work and return the context to the caller. NULL is valid. */
void fst_async_drain(fst_async*writer);
void fst_async_destroy(fst_async*writer);

# endif
