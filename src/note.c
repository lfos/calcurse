/*
 * Calcurse - text-based organizer
 *
 * Copyright (c) 2004-2023 calcurse Development Team <misc@calcurse.org>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 *      - Redistributions of source code must retain the above
 *        copyright notice, this list of conditions and the
 *        following disclaimer.
 *
 *      - Redistributions in binary form must reproduce the above
 *        copyright notice, this list of conditions and the
 *        following disclaimer in the documentation and/or other
 *        materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 * "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 * LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 * A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 * OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 * LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 * Send your feedback or comments to : misc@calcurse.org
 * Calcurse home page : http://calcurse.org
 *
 */

#include <ctype.h>
#include <unistd.h>
#include <dirent.h>

#include "calcurse.h"
#include "sha1.h"

struct note_gc_hash {
	char *hash;
	char buf[MAX_NOTESIZ + 1];
	 HTABLE_ENTRY(note_gc_hash);
};

static void note_gc_extract_key(struct note_gc_hash *, const char **,
				int *);
static int note_gc_cmp(struct note_gc_hash *, struct note_gc_hash *);

HTABLE_HEAD(htp, NOTE_GC_HSIZE, note_gc_hash);
HTABLE_PROTOTYPE(htp, note_gc_hash)
    HTABLE_GENERATE(htp, note_gc_hash, note_gc_extract_key, note_gc_cmp)

/* Create note file from a string and return a newly allocated string that
 * contains its name. */
char *generate_note(const char *str)
{
	char *sha1 = mem_malloc(SHA1_DIGESTLEN * 2 + 1);
	char *notepath;
	struct io_atomic_file af;

	sha1_digest(str, sha1);
	asprintf(&notepath, "%s%s", path_notes, sha1);
	EXIT_IF(!io_atomic_open(&af, notepath),
		_("Warning: could not open %s, Aborting..."), notepath);
	fputs(str, af.fp);
	EXIT_IF(!io_atomic_commit(&af),
		_("Warning: could not write %s, Aborting..."), notepath);

	mem_free(notepath);
	return sha1;
}

/* Edit a note with an external editor. */
void edit_note(char **note, const char *editor)
{
	char *tmpprefix = NULL, *tmppath = NULL;
	char *notepath = NULL;
	char *sha1 = mem_malloc(SHA1_DIGESTLEN * 2 + 1);
	FILE *fp;

	asprintf(&tmpprefix, "%s/calcurse-note", get_tempdir());
	if ((tmppath = new_tempfile(tmpprefix)) == NULL)
		goto cleanup;

	if (*note != NULL) {
		asprintf(&notepath, "%s%s", path_notes, *note);
		io_file_cp(notepath, tmppath);
	}

	const char *arg[] = { editor, tmppath, NULL };
	wins_launch_external(arg);

	if ((fp = fopen(tmppath, "r"))) {
		sha1_stream(fp, sha1);
		fclose(fp);
		if (*note)
			mem_free(*note);
		*note = sha1;
		sha1 = NULL;

		if (notepath)
			mem_free(notepath);
		asprintf(&notepath, "%s%s", path_notes, *note);
		io_file_cp(tmppath, notepath);
	}

	unlink(tmppath);

cleanup:
	if (sha1)
		mem_free(sha1);
	if (notepath)
		mem_free(notepath);
	mem_free(tmpprefix);
	mem_free(tmppath);
}

/* View a note in an external pager. */
void view_note(const char *note, const char *pager)
{
	char *fullname;

	if (note == NULL)
		return;
	asprintf(&fullname, "%s%s", path_notes, note);

	const char *arg[] = { pager, fullname, NULL };
	wins_launch_external(arg);

	mem_free(fullname);
}

/* Erase a note previously attached to an item. */
void erase_note(char **note)
{
	if (*note == NULL)
		return;
	mem_free(*note);
	*note = NULL;
}

/* Check whether a note file exists. */
static int note_exists(const char *name)
{
	char *notepath;
	int ret;

	asprintf(&notepath, "%s%s", path_notes, name);
	ret = (access(notepath, F_OK) == 0);
	mem_free(notepath);

	return ret;
}

/*
 * Read a serialized note file name from a stream and deserialize it.
 *
 * Note file names are SHA1 hashes in hexadecimal representation. Versions of
 * calcurse before 3.0.0 used random names of six alphanumeric characters
 * instead; since an item description can just as well start with a six-letter
 * word, such names are only accepted if the note file exists. The name is
 * followed by a blank. If there is no note file name at the current position,
 * the position is restored and 0 is returned, so that the text can be read as
 * part of the item description.
 */
int note_read(char *buffer, FILE * fp)
{
	long pos = ftell(fp);
	int len, c;

	for (len = 0; len < MAX_NOTESIZ; len++) {
		c = getc(fp);
		if (c == EOF || !isalnum(c))
			break;
		buffer[len] = c;
	}
	if (len == MAX_NOTESIZ)
		c = getc(fp);
	buffer[len] = '\0';

	if (c == ' ') {
		if (len == MAX_NOTESIZ &&
		    strspn(buffer, "0123456789abcdef") == MAX_NOTESIZ)
			return 1;
		if (len == 6 && note_exists(buffer))
			return 1;
	}

	buffer[0] = '\0';
	fseek(fp, pos, SEEK_SET);
	return 0;
}

/* Read the contents of a note file */
void note_read_contents(char *buffer, size_t buffer_len, FILE * fp)
{
	size_t read_count = fread(buffer, 1, buffer_len, fp);
	if (read_count != buffer_len)
		buffer[read_count] = '\0';
	else
		memcpy(&buffer[buffer_len - 4], "...\0", 4);
}


static void
note_gc_extract_key(struct note_gc_hash *data, const char **key, int *len)
{
	*key = data->hash;
	*len = strlen(data->hash);
}

static int note_gc_cmp(struct note_gc_hash *a, struct note_gc_hash *b)
{
	return strcmp(a->hash, b->hash);
}

/* Spot and unlink unused note files. */
void note_gc(void)
{
	struct htp gc_htable = HTABLE_INITIALIZER(&gc_htable);
	struct note_gc_hash *hp;
	DIR *dirp;
	struct dirent *dp;
	llist_item_t *i;
	struct note_gc_hash tmph;
	char *notepath;

	if (!(dirp = opendir(path_notes)))
		return;

	/* Insert all note file names into a hash table. */
	do {
		if ((dp = readdir(dirp)) && *(dp->d_name) != '.') {
			hp = mem_malloc(sizeof(struct note_gc_hash));

			strncpy(hp->buf, dp->d_name, MAX_NOTESIZ + 1);
			hp->buf[MAX_NOTESIZ] = '\0';
			hp->hash = hp->buf;

			HTABLE_INSERT(htp, &gc_htable, hp);
		}
	}
	while (dp);

	closedir(dirp);

	/* Remove hashes that are actually in use. */
	LLIST_TS_FOREACH(&alist_p, i) {
		struct apoint *apt = LLIST_GET_DATA(i);
		if (apt->note) {
			tmph.hash = apt->note;
			mem_free(HTABLE_REMOVE(htp, &gc_htable, &tmph));
		}
	}

	LLIST_FOREACH(&eventlist, i) {
		struct event *ev = LLIST_GET_DATA(i);
		if (ev->note) {
			tmph.hash = ev->note;
			mem_free(HTABLE_REMOVE(htp, &gc_htable, &tmph));
		}
	}

	LLIST_TS_FOREACH(&recur_alist_p, i) {
		struct recur_apoint *rapt = LLIST_GET_DATA(i);
		if (rapt->note) {
			tmph.hash = rapt->note;
			mem_free(HTABLE_REMOVE(htp, &gc_htable, &tmph));
		}
	}

	LLIST_FOREACH(&recur_elist, i) {
		struct recur_event *rev = LLIST_GET_DATA(i);
		if (rev->note) {
			tmph.hash = rev->note;
			mem_free(HTABLE_REMOVE(htp, &gc_htable, &tmph));
		}
	}

	LLIST_FOREACH(&todolist, i) {
		struct todo *todo = LLIST_GET_DATA(i);
		if (todo->note) {
			tmph.hash = todo->note;
			mem_free(HTABLE_REMOVE(htp, &gc_htable, &tmph));
		}
	}

	/* Unlink unused note files. */
	HTABLE_FOREACH(hp, htp, &gc_htable) {
		asprintf(&notepath, "%s%s", path_notes, hp->hash);
		unlink(notepath);
		mem_free(notepath);
	}
}
