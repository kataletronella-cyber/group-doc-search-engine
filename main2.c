#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DOCS 10
#define MAX_TITLE 128
#define MAX_TEXT 2048
#define MAX_QUERY 256
#define MAX_SNIPPET 512

typedef struct {
    int id;
    char title[MAX_TITLE];
    char text[MAX_TEXT];
} Document;

typedef struct {
    int doc_index;
    int score;
    char snippet[MAX_SNIPPET];
} SearchResult;

typedef struct {
    char word[64];
    int count;
} TermFreq;

/* ---------- Input Helper ---------- */

int get_safe_choice(int *choice) {
    char buffer[256];

    if (fgets(buffer, sizeof(buffer), stdin) == NULL) {
        return 0;
    }

    if (strchr(buffer, '\n') == NULL) {
        int c;
        while ((c = getchar()) != '\n' && c != EOF);
    }

    char *endptr;
    long val = strtol(buffer, &endptr, 10);

    if (endptr == buffer) return -1;

    while (*endptr != '\0') {
        if (*endptr != '\n' && *endptr != ' ' && *endptr != '\r' && *endptr != '\t') {
            return -1;
        }
        endptr++;
    }

    *choice = (int)val;
    return 1;
}

static void read_line(const char *prompt, char *buf, size_t size) {
    printf("%s", prompt);
    if (fgets(buf, (int)size, stdin) == NULL) {
        buf[0] = '\0';
        return;
    }
    buf[strcspn(buf, "\r\n")] = '\0';
}

/* ---------- String & Token Utilities ---------- */

static void to_lower_str(const char *src, char *dst, size_t size) {
    size_t i = 0;
    while (src[i] != '\0' && i + 1 < size) {
        dst[i] = (char)tolower((unsigned char)src[i]);
        i++;
    }
    dst[i] = '\0';
}

static void flatten_whitespace(const char *src, char *dst, size_t size) {
    size_t i = 0, j = 0;
    int in_space = 0;
    while (src[i] != '\0' && j + 1 < size) {
        unsigned char ch = (unsigned char)src[i];
        if (isspace(ch)) {
            if (!in_space && j > 0) {
                dst[j++] = ' ';
                in_space = 1;
            }
        } else {
            dst[j++] = (char)ch;
            in_space = 0;
        }
        i++;
    }
    if (j > 0 && dst[j - 1] == ' ') {
        j--;
    }
    dst[j] = '\0';
}

static int is_word_char(unsigned char c) {
    return isalnum(c) || c == '\'';
}

/* ---------- Sample Collection Loader ---------- */

static int load_sample_collection(Document docs[], int max_docs) {
    const Document sample[] = {
        {
            1,
            "Solar Microgrids Overview",
            "Solar panels are widely used in remote communities. Solar power is clean, scalable, "
            "and paired with battery storage to stabilize local microgrids during peak evening demand."
        },
        {
            2,
            "Wind and Hydro Storage",
            "Wind turbines generate variable output across coastal regions. Pumped hydro and grid "
            "batteries balance supply when wind speeds drop or solar generation slows down at night."
        },
        {
            3,
            "Smart Metering and Energy Efficiency",
            "Smart meters help households track daily energy usage. Efficiency upgrades such as LED "
            "lighting and heat pumps reduce overall electricity demand on distribution feeders."
        },
        {
            4,
            "Urban Transit and Electrification",
            "Electric buses and rail transit lower urban emissions. Charging depots coordinate with "
            "grid operators to schedule charging off-peak and integrate renewable solar energy."
        }
    };

    int count = (int)(sizeof(sample) / sizeof(sample[0]));
    if (count > max_docs) count = max_docs;
    for (int i = 0; i < count; i++) {
        docs[i] = sample[i];
    }
    return count;
}

/* ---------- 1. Search-Result Snippets ---------- */

static void build_snippet(const char *text, const char *query, char *out, size_t out_size) {
    char clean[MAX_TEXT];
    char lower_clean[MAX_TEXT];
    char lower_query[MAX_QUERY];

    out[0] = '\0';
    if (!text || text[0] == '\0' || out_size == 0) return;

    flatten_whitespace(text, clean, sizeof(clean));
    to_lower_str(clean, lower_clean, sizeof(lower_clean));
    to_lower_str(query ? query : "", lower_query, sizeof(lower_query));

    size_t text_len = strlen(clean);
    size_t best_pos = text_len;
    size_t best_len = 0;

    char q_copy[MAX_QUERY];
    strncpy(q_copy, lower_query, sizeof(q_copy) - 1);
    q_copy[sizeof(q_copy) - 1] = '\0';

    char *saveptr = NULL;
    char *tok = strtok_r(q_copy, " ,.;:!?()[]{}\"'", &saveptr);
    while (tok != NULL) {
        size_t tlen = strlen(tok);
        if (tlen > 0) {
            char *match = strstr(lower_clean, tok);
            if (match != NULL) {
                size_t pos = (size_t)(match - lower_clean);
                if (pos < best_pos || (pos == best_pos && tlen > best_len)) {
                    best_pos = pos;
                    best_len = tlen;
                }
            }
        }
        tok = strtok_r(NULL, " ,.;:!?()[]{}\"'", &saveptr);
    }

    const int context = 35;
    if (best_pos == text_len) {
        size_t n = text_len < 90 ? text_len : 90;
        snprintf(out, out_size, "%.*s%s", (int)n, clean, n < text_len ? "..." : "");
        return;
    }

    size_t start = (best_pos > (size_t)context) ? (best_pos - (size_t)context) : 0;
    size_t end = best_pos + best_len + (size_t)context;
    if (end > text_len) end = text_len;

    size_t pos_out = 0;
    if (start > 0 && pos_out + 4 < out_size) {
        pos_out += (size_t)snprintf(out + pos_out, out_size - pos_out, "...");
    }
    if (best_pos > start && pos_out < out_size) {
        pos_out += (size_t)snprintf(out + pos_out, out_size - pos_out, "%.*s",
                                   (int)(best_pos - start), clean + start);
    }
    if (pos_out < out_size) {
        pos_out += (size_t)snprintf(out + pos_out, out_size - pos_out, "[%.*s]",
                                   (int)best_len, clean + best_pos);
    }
    if (end > best_pos + best_len && pos_out < out_size) {
        pos_out += (size_t)snprintf(out + pos_out, out_size - pos_out, "%.*s",
                                   (int)(end - (best_pos + best_len)),
                                   clean + best_pos + best_len);
    }
    if (end < text_len && pos_out + 4 < out_size) {
        snprintf(out + pos_out, out_size - pos_out, "...");
    }
}

static int score_document(const Document *doc, const char *query) {
    char lower_text[MAX_TEXT];
    char lower_query[MAX_QUERY];
    char q_copy[MAX_QUERY];

    to_lower_str(doc->text, lower_text, sizeof(lower_text));
    to_lower_str(query, lower_query, sizeof(lower_query));
    strncpy(q_copy, lower_query, sizeof(q_copy) - 1);
    q_copy[sizeof(q_copy) - 1] = '\0';

    int score = 0;
    char *saveptr = NULL;
    char *tok = strtok_r(q_copy, " ,.;:!?()[]{}\"'", &saveptr);
    while (tok != NULL) {
        size_t tlen = strlen(tok);
        if (tlen > 0) {
            const char *p = lower_text;
            while ((p = strstr(p, tok)) != NULL) {
                score++;
                p += tlen;
            }
        }
        tok = strtok_r(NULL, " ,.;:!?()[]{}\"'", &saveptr);
    }
    return score;
}

/* ---------- 2. Document Preview & Term-Frequency Bar Summaries ---------- */

static int cmp_term_freq(const void *a, const void *b) {
    const TermFreq *ta = (const TermFreq *)a;
    const TermFreq *tb = (const TermFreq *)b;
    if (tb->count != ta->count) {
        return tb->count - ta->count;
    }
    return strcmp(ta->word, tb->word);
}

static void print_term_frequency_bars(const char *text, int top_n, int max_bar) {
    TermFreq freqs[256];
    int unique_count = 0;

    size_t i = 0, len = strlen(text);
    while (i < len) {
        while (i < len && !is_word_char((unsigned char)text[i])) i++;
        char word[64];
        size_t wlen = 0;
        while (i < len && is_word_char((unsigned char)text[i])) {
            if (wlen + 1 < sizeof(word)) {
                word[wlen++] = (char)tolower((unsigned char)text[i]);
            }
            i++;
        }
        word[wlen] = '\0';
        if (wlen == 0) continue;

        int found = -1;
        for (int k = 0; k < unique_count; k++) {
            if (strcmp(freqs[k].word, word) == 0) {
                found = k;
                break;
            }
        }
        if (found >= 0) {
            freqs[found].count++;
        } else if (unique_count < 256) {
            strncpy(freqs[unique_count].word, word, sizeof(freqs[unique_count].word) - 1);
            freqs[unique_count].word[sizeof(freqs[unique_count].word) - 1] = '\0';
            freqs[unique_count].count = 1;
            unique_count++;
        }
    }

    if (unique_count == 0) {
        printf("  (No terms found)\n");
        return;
    }

    qsort(freqs, (size_t)unique_count, sizeof(TermFreq), cmp_term_freq);

    int limit = unique_count < top_n ? unique_count : top_n;
    int highest = freqs[0].count > 0 ? freqs[0].count : 1;

    printf("  Top %d Frequent Terms:\n", limit);
    for (int k = 0; k < limit; k++) {
        int bar_len = (freqs[k].count * max_bar) / highest;
        if (bar_len < 1 && freqs[k].count > 0) bar_len = 1;
        if (bar_len > max_bar) bar_len = max_bar;

        char bar[64];
        for (int b = 0; b < bar_len; b++) bar[b] = '#';
        bar[bar_len] = '\0';

        printf("  %-14s | %-*s (%d)\n", freqs[k].word, max_bar, bar, freqs[k].count);
    }
}

static void show_document_view(const Document *doc) {
    char flat[MAX_TEXT];
    flatten_whitespace(doc->text, flat, sizeof(flat));

    printf("\n--- Document #%d: %s ---\n", doc->id, doc->title);
    printf("Preview: %s\n\n", flat);
    print_term_frequency_bars(doc->text, 5, 20);
}

static void show_statistics(const Document docs[], int doc_count) {
    printf("\n=== Collection Statistics & Top Terms ===\n");
    printf("Total documents: %d\n", doc_count);
    for (int i = 0; i < doc_count; i++) {
        printf("\n[Doc #%d] %s\n", docs[i].id, docs[i].title);
        print_term_frequency_bars(docs[i].text, 5, 18);
    }
}

/* ---------- 3. Structured report.csv + report.txt Export ---------- */

static void write_csv_cell(FILE *fp, const char *val) {
    if (!val) val = "";
    int needs_quotes = 0;
    for (const char *p = val; *p != '\0'; p++) {
        if (*p == ',' || *p == '"' || *p == '\n' || *p == '\r') {
            needs_quotes = 1;
            break;
        }
    }
    if (!needs_quotes) {
        fputs(val, fp);
        return;
    }
    fputc('"', fp);
    for (const char *p = val; *p != '\0'; p++) {
        if (*p == '"') fputc('"', fp);
        fputc(*p, fp);
    }
    fputc('"', fp);
}

static void save_reports(const Document docs[], int doc_count,
                         const SearchResult results[], int result_count,
                         const char *last_query, int top_k, int searches_run) {
    FILE *ftxt = fopen("report.txt", "w");
    FILE *fcsv = fopen("report.csv", "w");

    if (!ftxt || !fcsv) {
        if (ftxt) fclose(ftxt);
        if (fcsv) fclose(fcsv);
        printf("Error saving report files.\n");
        return;
    }

    /* report.txt */
    fprintf(ftxt, "=== Document Search Report ===\n");
    fprintf(ftxt, "Documents in collection: %d\n", doc_count);
    fprintf(ftxt, "Top-K setting: %d\n", top_k);
    fprintf(ftxt, "Searches run: %d\n", searches_run);
    fprintf(ftxt, "Last query: %s\n\n", last_query[0] ? last_query : "(none)");

    if (result_count > 0) {
        fprintf(ftxt, "Top Search Results:\n");
        for (int i = 0; i < result_count; i++) {
            const Document *d = &docs[results[i].doc_index];
            fprintf(ftxt, "%d. [Doc #%d] %s (score=%d)\n   Snippet: %s\n",
                    i + 1, d->id, d->title, results[i].score, results[i].snippet);
        }
    } else {
        fprintf(ftxt, "No search results recorded yet.\n");
    }

    /* report.csv */
    fprintf(fcsv, "record_type,rank,doc_id,title,score,snippet\n");
    for (int i = 0; i < result_count; i++) {
        const Document *d = &docs[results[i].doc_index];
        fprintf(fcsv, "search_result,%d,%d,", i + 1, d->id);
        write_csv_cell(fcsv, d->title);
        fprintf(fcsv, ",%d,", results[i].score);
        write_csv_cell(fcsv, results[i].snippet);
        fputc('\n', fcsv);
    }

    fprintf(fcsv, "\nrecord_type,metric,value\n");
    fprintf(fcsv, "statistic,total_documents,%d\n", doc_count);
    fprintf(fcsv, "statistic,top_k,%d\n", top_k);
    fprintf(fcsv, "statistic,searches_run,%d\n", searches_run);
    fprintf(fcsv, "statistic,last_result_count,%d\n", result_count);
    fprintf(fcsv, "statistic,last_query,");
    write_csv_cell(fcsv, last_query[0] ? last_query : "(none)");
    fputc('\n', fcsv);

    fclose(ftxt);
    fclose(fcsv);
    printf("Reports saved to report.txt and report.csv\n");
}

/* ---------- Main Menu ---------- */

int main(void) {
    int choice;
    int collection_loaded = 0;
    int index_ready = 0;
    int has_results_or_stats = 0;

    Document docs[MAX_DOCS];
    int doc_count = 0;
    int top_k = 3;
    int searches_run = 0;
    char last_query[MAX_QUERY] = "";
    SearchResult last_results[MAX_DOCS];
    int last_result_count = 0;

    do {
        printf("\n===== Document Search =====\n");
        printf("1. Load Collection\n");
        printf("2. Build Index\n");
        printf("3. Show Statistics\n");
        printf("4. Search\n");
        printf("5. View Document\n");
        printf("6. Set Number of Results (current: %d)\n", top_k);
        printf("7. Save Report\n");
        printf("8. Save Index\n");
        printf("9. Load Index\n");
        printf("0. Exit\n");
        printf("Choice: ");

        if (get_safe_choice(&choice) != 1) {
            printf("Invalid input. Please enter a number.\n");
            continue;
        }

        switch (choice) {
            case 1:
                doc_count = load_sample_collection(docs, MAX_DOCS);
                collection_loaded = (doc_count > 0);
                index_ready = 0;
                last_result_count = 0;
                printf("Collection loaded successfully (%d documents).\n", doc_count);
                break;

            case 2:
                if (!collection_loaded) {
                    printf("Please load a collection first (option 1).\n");
                    break;
                }
                index_ready = 1;
                printf("Index built successfully.\n");
                break;

            case 3:
                if (!collection_loaded || !index_ready) {
                    printf("Collection or index not ready yet.\n");
                    break;
                }
                show_statistics(docs, doc_count);
                has_results_or_stats = 1;
                break;

            case 4: {
                if (!index_ready) {
                    printf("Please build or load an index first.\n");
                    break;
                }
                char query[MAX_QUERY];
                read_line("Enter search query: ", query, sizeof(query));
                if (query[0] == '\0') {
                    printf("Query cannot be empty.\n");
                    break;
                }

                SearchResult matches[MAX_DOCS];
                int match_count = 0;

                for (int i = 0; i < doc_count; i++) {
                    int s = score_document(&docs[i], query);
                    if (s > 0) {
                        matches[match_count].doc_index = i;
                        matches[match_count].score = s;
                        build_snippet(docs[i].text, query,
                                      matches[match_count].snippet,
                                      sizeof(matches[match_count].snippet));
                        match_count++;
                    }
                }

                for (int a = 0; a < match_count; a++) {
                    for (int b = a + 1; b < match_count; b++) {
                        if (matches[b].score > matches[a].score) {
                            SearchResult tmp = matches[a];
                            matches[a] = matches[b];
                            matches[b] = tmp;
                        }
                    }
                }

                int limit = match_count < top_k ? match_count : top_k;
                strncpy(last_query, query, sizeof(last_query) - 1);
                last_query[sizeof(last_query) - 1] = '\0';
                last_result_count = limit;
                for (int i = 0; i < limit; i++) {
                    last_results[i] = matches[i];
                }
                searches_run++;
                has_results_or_stats = 1;

                printf("\n--- Top %d Search Results for \"%s\" ---\n", limit, query);
                if (limit == 0) {
                    printf("No matching documents found.\n");
                } else {
                    for (int i = 0; i < limit; i++) {
                        const Document *d = &docs[last_results[i].doc_index];
                        printf("%d. [Doc #%d] %s (score: %d)\n   %s\n",
                               i + 1, d->id, d->title, last_results[i].score,
                               last_results[i].snippet);
                    }
                }
                break;
            }

            case 5: {
                if (!collection_loaded) {
                    printf("Please load a collection first.\n");
                    break;
                }
                printf("Enter document ID (1-%d): ", doc_count);
                int doc_id = 0;
                if (get_safe_choice(&doc_id) != 1) {
                    printf("Invalid document ID.\n");
                    break;
                }
                int found_idx = -1;
                for (int i = 0; i < doc_count; i++) {
                    if (docs[i].id == doc_id) {
                        found_idx = i;
                        break;
                    }
                }
                if (found_idx < 0) {
                    printf("Document #%d not found.\n", doc_id);
                } else {
                    show_document_view(&docs[found_idx]);
                    has_results_or_stats = 1;
                }
                break;
            }

            case 6: {
                printf("Enter number of top results (K): ");
                int k = 0;
                if (get_safe_choice(&k) != 1 || k <= 0) {
                    printf("Please enter a positive integer.\n");
                } else {
                    top_k = k;
                    printf("Top-K set to %d.\n", top_k);
                }
                break;
            }

            case 7:
                if (!has_results_or_stats) {
                    printf("Nothing to save yet.\n");
                    break;
                }
                save_reports(docs, doc_count, last_results, last_result_count,
                             last_query, top_k, searches_run);
                break;

            case 8:
                if (!index_ready) {
                    printf("Build or load an index first before saving.\n");
                } else {
                    printf("Index saved (stub).\n");
                }
                break;

            case 9:
                if (!collection_loaded) {
                    printf("Load a collection first (option 1).\n");
                } else {
                    index_ready = 1;
                    printf("Index loaded (stub).\n");
                }
                break;

            case 0:
                printf("Exiting program...\n");
                break;

            default:
                printf("Unknown option. Choose between 0 and 9.\n");
        }
    } while (choice != 0);

    return 0;
}