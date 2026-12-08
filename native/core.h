#pragma once
#include <cstddef>
#include <cstdint>

// Rust owns documents, immutable parse trees and returned strings. Qt copies strings before release.
extern "C" {
struct Document;
struct Rendered;
Document *fastmark_document_new();
void fastmark_document_free(Document *);
char *fastmark_open(Document *, const char *path);
char *fastmark_save(Document *, const char *path, const char *utf8, size_t size);
Rendered *fastmark_render(const char *utf8, size_t size, bool retainSource = false);
const uint8_t *fastmark_raw_block(const Rendered *, size_t index, size_t *length);
void fastmark_render_free(Rendered *);
void fastmark_shared_edges(const Rendered *, const Rendered *, size_t *prefix, size_t *suffix);
size_t fastmark_block_count(const Rendered *);
const uint8_t *fastmark_block(const Rendered *, size_t index, size_t *length);
size_t fastmark_note(const Rendered *, size_t id);
size_t fastmark_block_at(const Rendered *, double sourceLine, double *fraction);
double fastmark_line_at(const Rendered *, size_t index, double fraction);
void fastmark_string_free(char *);
}
