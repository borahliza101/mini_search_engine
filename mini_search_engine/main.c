#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "indexer.h"

/* declarations from search.c */
typedef struct { int doc_id; double score; } DocScore;
DocScore *score_tfidf(InvertedIndex *idx, const char *query, int *num_results);
void print_topk_results(InvertedIndex *idx, DocScore *results, int num_results, int k);

static int file_exists(const char *path) {
    struct stat st;
    return (stat(path, &st) == 0);
}

int main(int argc, char **argv) {
    const char *cran_default = "cranfield/cran.all.1400";
    const char *docs_folder = "docs";

    InvertedIndex *idx = index_create();
    if (!idx) return 1;

    if (argc > 1 && file_exists(argv[1])) {
        printf("Loading Cranfield file: %s\n", argv[1]);
        if (load_cranfield_dataset(idx, argv[1]) != 0) {
            fprintf(stderr, "Failed to load cranfield file %s\n", argv[1]);
            index_destroy(idx);
            return 1;
        }
    } else if (file_exists(cran_default)) {
        printf("Loading default Cranfield file: %s\n", cran_default);
        if (load_cranfield_dataset(idx, cran_default) != 0) {
            fprintf(stderr, "Failed to load cranfield file %s\n", cran_default);
            index_destroy(idx);
            return 1;
        }
    } else {
        printf("No Cranfield file found; loading .txt files from folder '%s'\n", docs_folder);
        if (load_documents_from_folder(idx, docs_folder) != 0) {
            fprintf(stderr, "Failed to load documents from %s\n", docs_folder);
            index_destroy(idx);
            return 1;
        }
    }

    printf("Indexed %d documents.\n", idx->num_docs);
    printf("Enter queries (type ':q' or 'exit' to quit)\n");

    char line[512];
    while (1) {
        printf("\nquery> ");
        if (!fgets(line, sizeof(line), stdin)) break;
        char *nl = strchr(line, '\n'); if (nl) *nl = '\0';
        if (strcmp(line, ":q") == 0 || strcmp(line, "exit") == 0) break;
        if (line[0] == '\0') continue;

        int num_results = 0;
        DocScore *results = score_tfidf(idx, line, &num_results);
        if (!results || num_results == 0) {
            printf("No documents found for the query.\n");
            free(results);
            continue;
        }
        print_topk_results(idx, results, num_results, 10);
        free(results);
    }

    index_destroy(idx);
    printf("Goodbye.\n");
    return 0;
}
