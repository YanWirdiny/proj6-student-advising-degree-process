// The current student's routes: upload and read the degree audit, the dashboard, and removing the
// audit. The plan routes are attached with them (routes_plan.cpp).

#include "routes.h"
#include "dashboard.h"
#include "pdf_text.h"

using namespace std;

void registerStudentRoutes(httplib::Server& server, const AppData& app, StudentStore& store, PlanStore& plan) {
    server.set_payload_max_length(kMaxAuditBytes);

    // Body: the PDF itself (Content-Type: application/pdf). Never stored; only the parse is kept.
    server.Post("/api/me/audit", [&store, &plan](const httplib::Request& req, httplib::Response& res) {
        if (!looksLikePdf(req.body))
            return sendJson(res, errorJson("the file is not a PDF"), 400);

        string text, error;
        if (!pdfToText(req.body, text, error)) {
            int status = error.find("not found") != string::npos ? 503 : 422;   // missing tool vs bad file
            return sendJson(res, errorJson(error), status);
        }

        AuditData audit = parseAuditText(text);
        if (!isUsableAudit(audit)) {
            json body = errorJson("this PDF does not look like a UMass Boston degree audit");
            body["warnings"] = audit.warnings;
            return sendJson(res, body, 422);
        }
        if (!store.set(audit, error)) return sendJson(res, errorJson(error), 500);

        json body = meJson(audit);
        for (const string& note : planFollowsAudit(plan, audit, currentTerm())) body["warnings"].push_back(note);
        sendJson(res, body);
    });

    server.Get("/api/me", [&store](const httplib::Request&, httplib::Response& res) {
        optional<AuditData> audit = store.get();
        if (!audit) return sendNoAudit(res);
        sendJson(res, meJson(*audit));
    });

    server.Get("/api/me/dashboard", [&app, &store, &plan](const httplib::Request&, httplib::Response& res) {
        optional<AuditData> audit = store.get();
        if (!audit) return sendNoAudit(res);
        sendJson(res, dashboardJson(app, *audit, currentTerm(), plan.entries()));
    });

    // The plan belongs to the student: removing the audit removes it too.
    server.Delete("/api/me/audit", [&store, &plan](const httplib::Request&, httplib::Response& res) {
        string error;
        if (!store.clear(error)) return sendJson(res, errorJson(error), 500);
        if (!plan.clear(error)) return sendJson(res, errorJson(error), 500);
        res.status = 204;
    });

    registerPlanRoutes(server, app, store, plan);
}
