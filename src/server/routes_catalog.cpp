// The catalog routes: health, course search, one course, and JSON errors for every /api route.

#include "routes.h"

using namespace std;

void registerRoutes(httplib::Server& server, const AppData& app) {
    server.Get("/api/health", [&app](const httplib::Request&, httplib::Response& res) {
        sendJson(res, healthJson(app));
    });

    server.Get("/api/courses", [&app](const httplib::Request& req, httplib::Response& res) {
        SearchParams params;
        string problem = parseSearchParams(req, params);
        if (!problem.empty()) return sendJson(res, errorJson(problem), 400);
        sendJson(res, searchJson(app, params));
    });

    // The code may be written any way normalizeCode accepts: /api/courses/cs%20310 works.
    server.Get(R"(/api/courses/([^/]+))", [&app](const httplib::Request& req, httplib::Response& res) {
        const string code   = req.matches[1];
        const Course* course = app.catalog.find(code);
        if (!course) return sendJson(res, errorJson("unknown course " + code), 404);
        sendJson(res, { { "course", courseJson(*course) }, { "satisfies", nullptr } });
    });

    // Any /api error without a body gets the contract's JSON error instead of an HTML page.
    // Routes that answer with their own message ("unknown course") already have a body: keep it.
    server.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
        if (req.path.rfind("/api/", 0) != 0 || !res.body.empty()) return;
        if (res.status == 404)
            sendJson(res, errorJson("no such endpoint: " + req.method + " " + req.path), 404);
        else if (res.status == 413)
            sendJson(res, errorJson("the file is too large (max 5 MB)"), 413);
    });
}
