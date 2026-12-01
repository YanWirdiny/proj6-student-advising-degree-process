#include <gtest/gtest.h>
#include <fstream>
#include <sstream>
#include "pdf_text.h"

using namespace std;

static const string kFixture = string(PROJECT_DIR) + "/test/fixtures/pseudo-audit_1.pdf";

static bool pdftotextInstalled() {
    string text, error;
    pdfToText("%PDF-1.4 not really", text, error);   // fails either way; the message tells which
    return error.find("not found") == string::npos;
}

TEST(PdfTextTest, RejectsNonPdf) {
    string text, error;
    EXPECT_FALSE(looksLikePdf("hello"));
    EXPECT_FALSE(looksLikePdf(""));
    EXPECT_TRUE(looksLikePdf("%PDF-1.7\n..."));
    EXPECT_FALSE(pdfToText("PK\x03\x04 a zip file", text, error));
    EXPECT_EQ(error, "the file is not a PDF");
}

TEST(PdfTextTest, BrokenPdfFailsCleanly) {
    if (!pdftotextInstalled()) GTEST_SKIP() << "pdftotext not installed (brew install poppler)";
    string text, error;
    EXPECT_FALSE(pdfToText("%PDF-1.4 truncated garbage", text, error));
    EXPECT_EQ(error, "pdftotext could not read this PDF");
    EXPECT_TRUE(text.empty());
}

TEST(PdfTextTest, ExtractsPseudoAudit) {
    if (!pdftotextInstalled()) GTEST_SKIP() << "pdftotext not installed (brew install poppler)";
    ifstream in(kFixture, ios::binary);
    if (!in) GTEST_SKIP() << "fixture missing: " << kFixture;
    stringstream bytes;
    bytes << in.rdbuf();

    string text, error;
    ASSERT_TRUE(pdfToText(bytes.str(), text, error)) << error;
    EXPECT_NE(text.find("Baptiste, Nadia R"), string::npos);
    EXPECT_NE(text.find("Catalog year: 2024FL"), string::npos);
}
