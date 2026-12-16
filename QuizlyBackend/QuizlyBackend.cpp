#include <iostream>
#include <nlohmann/json.hpp>
#include <httplib.h>
#include <random>
#include <iomanip>
#include <map>

using json = nlohmann::json;

int main()
{
    httplib::Server http;

    std::ifstream reposf("extras/repos.json");

    if (!reposf.is_open()) {
        std::cout << "extras/repos.json not found - closing server.";
        return 1;
    }

    std::string repos(
        (std::istreambuf_iterator<char>(reposf)),
        std::istreambuf_iterator<char>()
    );

    json jrepos = json::parse(repos);

    http.set_default_headers({
        {"Access-Control-Allow-Origin", "*"},
        {"Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS"},
        {"Access-Control-Allow-Headers", "Content-Type, Authorization"}
        });

    http.Options(".*", [](const httplib::Request&, httplib::Response& res) {
        res.status = 204;
        });

    http.set_mount_point("/", "./static");

    http.Get("/api/v1/quizzes", [repos](const httplib::Request& req, httplib::Response& res)
        {
            res.set_content(repos, "application/json");
        });
    
    http.Post("/api/v1/quizzes/get", [jrepos](const httplib::Request& req, httplib::Response& res) {
        json request = json::parse(req.body);

        if (!request.contains("name") || !request["name"].is_string()) {
            res.status = 400;
            res.set_content(R"({"error":"Missing or invalid name"})", "application/json");
            return;
        }

        std::string name = request["name"];

        if (!jrepos.contains(name)) {
            res.status = 404;
            res.set_content(R"({"error":"Quiz not found"})", "application/json");
            return;
        }

        json jrepo = jrepos[name];

        res.set_content(jrepo.dump(), "application/json");
        });


    http.Post("/api/v1/quizzes/start", [jrepos](const httplib::Request& req, httplib::Response& res) {
        json request = json::parse(req.body);

        if (!request.contains("name") || !request["name"].is_string()) {
            res.status = 400;
            res.set_content(R"({"error":"Missing or invalid name"})", "application/json");
            return;
        }

        std::string name = request["name"];

        if (!jrepos.contains(name)) {
            res.status = 404;
            res.set_content(R"({"error":"Quiz not found"})", "application/json");
            return;
        }

        json jrepo = jrepos[name];


        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, 999999);

        std::string code = std::to_string(dis(gen));
        code.insert(0, 6 - code.length(), '0');
        
        });

    http.listen("0.0.0.0", 8080);

    std::cout << "Running server on 0.0.0.0:8080\n";

    return 1;
}