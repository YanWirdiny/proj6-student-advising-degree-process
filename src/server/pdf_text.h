#pragma once
#include <string>
using namespace std;

// Text of a PDF with its visual layout kept (columns stay on one line), using Poppler's
// `pdftotext -layout`. Install once per machine: `brew install poppler`.
//
// `pdfBytes` is the uploaded file. Returns false and sets `error` when the bytes are not a
// PDF, pdftotext is missing, or extraction fails. The PDF is written to a private temporary
// file for pdftotext and deleted right after; nothing is kept.
bool pdfToText(const string& pdfBytes, string& text, string& error);

// True when the bytes start like a PDF file ("%PDF-").
bool looksLikePdf(const string& bytes);
