#define _GNU_SOURCE
#include "indexer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>

/* djb2 hash (case-insensitive) */
unsigned int hash_str(const char *str) {
    unsigned long hash = 5381;
    int c;
    while ((c = (unsigned char)*str++)) {
        c = tolower(c);
        hash = ((hash << 5) + hash) + c; /* hash * 33 + c */
    }
    return (unsigned int)(hash % HASH_SIZE);
}

InvertedIndex *index_create(void) {
    InvertedIndex *idx = calloc(1, sizeof(InvertedIndex));
    if (!idx) { perror("calloc"); return NULL; }
    idx->num_docs = 0;
    idx->doc_names = NULL;
    return idx;
}

static void free_postings(Posting *p) {
    while (p) {
        Posting *t = p->next;
        free(p);
        p = t;
    }
}

static void free_hashnode(HashNode *n) {
    if (!n) return;
    free(n->word);
    free_postings(n->postings);
    free(n);
}

void index_destroy(InvertedIndex *idx) {
    if (!idx) return;
    for (int i = 0; i < HASH_SIZE; ++i) {
        HashNode *n = idx->buckets[i];
        while (n) {
            HashNode *t = n->next;
            free_hashnode(n);
            n = t;
        }
    }
    if (idx->doc_names) {
        for (int i = 0; i < idx->num_docs; ++i) free(idx->doc_names[i]);
        free(idx->doc_names);
    }
    free(idx);
}

static HashNode *find_node_in_bucket(HashNode *bucket, const char *word) {
    HashNode *n = bucket;
    while (n) {
        if (strcmp(n->word, word) == 0) return n;
        n = n->next;
    }
    return NULL;
}

void index_add_token(InvertedIndex *idx, const char *token, int doc_id) {
    if (!idx || !token || token[0] == '\0') return;
    unsigned int h = hash_str(token);
    HashNode *node = find_node_in_bucket(idx->buckets[h], token);

    if (!node) {
        node = calloc(1, sizeof(HashNode));
        node->word = strdup(token);
        node->postings = NULL;
        node->doc_freq = 0;
        node->next = idx->buckets[h];
        idx->buckets[h] = node;
    }

    Posting *p = node->postings;
    while (p) {
        if (p->doc_id == doc_id) {
            p->tf++;
            return;
        }
        p = p->next;
    }

    Posting *newp = calloc(1, sizeof(Posting));
    newp->doc_id = doc_id;
    newp->tf = 1;
    newp->next = node->postings;
    node->postings = newp;
    node->doc_freq += 1;
}

void index_add_doc_text(InvertedIndex *idx, const char *doc_name, const char *text) {
    if (!idx || !doc_name || !text) return;
    idx->doc_names = realloc(idx->doc_names, sizeof(char*) * (idx->num_docs + 1));
    idx->doc_names[idx->num_docs] = strdup(doc_name);
    int doc_id = idx->num_docs++;
    char token[WORD_MAX];
    int ti = 0;
    for (const char *p = text; ; ++p) {
        if (isalpha((unsigned char)*p)) {
            if (ti < WORD_MAX-1) token[ti++] = tolower((unsigned char)*p);
        } else {
            if (ti > 0) {
                token[ti] = '\0';
                index_add_token(idx, token, doc_id);
                ti = 0;
            }
            if (*p == '\0') break;
        }
    }
}

/* Read entire file into malloc'd buffer; caller frees */
char *read_file_to_string(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    fseek(f, 0, SEEK_SET);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t r = fread(buf, 1, (size_t)sz, f);
    buf[r] = '\0';
    fclose(f);
    return buf;
}

/* Load all .txt files in given folder (non-recursive). Portable: use stat(). */
int load_documents_from_folder(InvertedIndex *idx, const char *folder) {
    DIR *d = opendir(folder);
    if (!d) { perror("opendir"); return -1; }
    struct dirent *ent;
    char fullpath[4096];
    struct stat st;

    while ((ent = readdir(d)) != NULL) {
        /* skip "." and ".." */
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        /* build full path */
        if (snprintf(fullpath, sizeof(fullpath), "%s/%s", folder, ent->d_name) >= (int)sizeof(fullpath))
            continue;

        /* determine type with stat (portable) */
        if (stat(fullpath, &st) != 0) {
            /* could not stat; skip */
            continue;
        }

        /* if regular file, check .txt extension */
        if (S_ISREG(st.st_mode)) {
            const char *name = ent->d_name;
            size_t len = strlen(name);
            if (len >= 4 && strcmp(name + len - 4, ".txt") == 0) {
                char *text = read_file_to_string(fullpath);
                if (text) {
                    index_add_doc_text(idx, name, text);
                    free(text);
                } else {
                    fprintf(stderr, "Warning: couldn't read %s\n", fullpath);
                }
            }
        }
    }
    closedir(d);
    return 0;
}

/* Parse cran.all.1400 format and index .T and .W fields */
int load_cranfield_dataset(InvertedIndex *idx, const char *cranfile_path) {
    if (!idx || !cranfile_path) return -1;
    FILE *fp = fopen(cranfile_path, "r");
    if (!fp) { perror("open cranfile"); return -1; }

    char line[1024];
    char *buffer = NULL;
    size_t buf_size = 0;
    int doc_id = 0;
    int in_text = 0; /* true when inside .T or .W */

    while (fgets(line, sizeof(line), fp)) {
        if (strncmp(line, ".I", 2) == 0) {
            /* finish previous doc if any */
            if (buffer && buf_size > 0) {
                char doc_name[64];
                snprintf(doc_name, sizeof(doc_name), "cran_doc_%d", doc_id);
                index_add_doc_text(idx, doc_name, buffer);
                free(buffer);
                buffer = NULL;
                buf_size = 0;
            }
            doc_id = atoi(line + 2);
            in_text = 0;
        } else if (strncmp(line, ".T", 2) == 0 || strncmp(line, ".W", 2) == 0) {
            in_text = 1;
        } else if (line[0] == '.' && (line[1] == 'A' || line[1] == 'B')) {
            in_text = 0;
        } else if (in_text) {
            size_t len = strlen(line);
            char *tmp = realloc(buffer, buf_size + len + 1);
            if (!tmp) { free(buffer); buffer = NULL; buf_size = 0; break; }
            buffer = tmp;
            memcpy(buffer + buf_size, line, len);
            buf_size += len;
            buffer[buf_size] = '\0';
        }
    }

    /* last doc */
    if (buffer && buf_size > 0) {
        char doc_name[64];
        snprintf(doc_name, sizeof(doc_name), "cran_doc_%d", doc_id);
        index_add_doc_text(idx, doc_name, buffer);
        free(buffer);
    }

    fclose(fp);
    return 0;
}
