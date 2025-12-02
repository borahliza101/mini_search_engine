#ifndef INDEXER_H
#define INDEXER_H

#include <stddef.h>

#define WORD_MAX 256
#define HASH_SIZE 10007

typedef struct Posting {
    int doc_id;
    int tf;
    struct Posting *next;
} Posting;

typedef struct HashNode {
    char *word;
    Posting *postings;
    int doc_freq;
    struct HashNode *next;
} HashNode;

typedef struct {
    HashNode *buckets[HASH_SIZE];
    int num_docs;
    char **doc_names;
} InvertedIndex;

/* index operations */
InvertedIndex *index_create(void);
void index_destroy(InvertedIndex *idx);

void index_add_doc_text(InvertedIndex *idx, const char *doc_name, const char *text);
void index_add_token(InvertedIndex *idx, const char *token, int doc_id);
unsigned int hash_str(const char *str);

char *read_file_to_string(const char *path);
int load_documents_from_folder(InvertedIndex *idx, const char *folder);

/* Cranfield loader: parse cran.all.1400 file and index .T and .W sections */
int load_cranfield_dataset(InvertedIndex *idx, const char *cranfile_path);

#endif /* INDEXER_H */
