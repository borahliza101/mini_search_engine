#include "indexer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

typedef struct {
    int doc_id;
    double score;
} DocScore;

/* Score documents for a (possibly multi-word) query using TF-IDF.
 * Returns a dynamically allocated array of DocScore (caller must free).
 * num_results set to number of docs with positive score.
 */
DocScore *score_tfidf(InvertedIndex *idx, const char *query, int *num_results) {
    if (!idx || !query || !num_results) return NULL;
    double *scores = calloc((size_t)idx->num_docs, sizeof(double));
    if (!scores) return NULL;

    char token[WORD_MAX];
    int j = 0;

    for (const char *p = query; ; ++p) {
        if (isalpha((unsigned char)*p)) {
            if (j < WORD_MAX-1) token[j++] = tolower((unsigned char)*p);
        } else {
            if (j > 0) {
                token[j] = '\0';
                unsigned int h = hash_str(token);
                HashNode *node = idx->buckets[h];
                while (node && strcmp(node->word, token) != 0) node = node->next;
                if (node && node->doc_freq > 0) {
                    double idf = log((double)idx->num_docs / (double)node->doc_freq);
                    for (Posting *p2 = node->postings; p2; p2 = p2->next) {
                        scores[p2->doc_id] += (double)p2->tf * idf;
                    }
                }
                j = 0;
            }
            if (*p == '\0') break;
        }
    }

    DocScore *results = malloc(sizeof(DocScore) * idx->num_docs);
    int cnt = 0;
    for (int i = 0; i < idx->num_docs; ++i) {
        if (scores[i] > 0.0) {
            results[cnt].doc_id = i;
            results[cnt].score = scores[i];
            cnt++;
        }
    }
    free(scores);
    *num_results = cnt;
    return results;
}

static int compare_ds(const void *a, const void *b) {
    double da = ((DocScore*)a)->score;
    double db = ((DocScore*)b)->score;
    if (da < db) return 1;
    if (da > db) return -1;
    return 0;
}

void print_topk_results(InvertedIndex *idx, DocScore *results, int num_results, int k) {
    if (!results || num_results <= 0) {
        printf("No matching documents found.\n");
        return;
    }
    qsort(results, (size_t)num_results, sizeof(DocScore), compare_ds);
    printf("\nTop %d results:\n", k);
    int printed = 0;
    for (int i = 0; i < num_results && printed < k; ++i) {
        int id = results[i].doc_id;
        printf("%2d) %-20s  Score: %.4f\n", printed + 1, idx->doc_names[id], results[i].score);
        printed++;
    }
}
