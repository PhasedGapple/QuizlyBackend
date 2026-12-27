#include <iostream>
#include <nlohmann/json.hpp>
#include <httplib.h>
#include <random>
#include <iomanip>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <thread>
#include <functional>


using json = nlohmann::json;

class Avatars {
public:
    int hat;
    int eyes;
    int mouth;
    int color;
};

class MultiplayerState {
public:
    std::string                                  Quiz;
    bool                                         gameStarted = false;
    int                                          currentQuestion = 0;
    std::unordered_map<std::string, std::string> userAuth;
    std::unordered_map<std::string, Avatars>     skins;
    std::vector<std::pair<std::string, int>>     leaderboard;
    bool                                         inQuestion;
    int                                          secondsLeft;
    int                                          timePerQuestion = 10;
    std::unordered_map<std::string, bool>        voted;
    std::string                                  question;
    json                                         answers;
    int                                          correctAnswer;
    int                                          rounds;
    std::string                                  host = "";
};

MultiplayerState addUser(MultiplayerState state, Avatars avatar, std::string authkey, std::string username)
{
    state.userAuth[authkey] = username;
    state.skins[username]   = avatar;

    state.leaderboard.push_back({ username, 0 });
    state.voted[username] = false;

    return state;
}


void roundworker(std::unordered_map<std::string, MultiplayerState>& multiplayer, std::string code)
{
    int times = 1;
    std::ifstream reposf("extras/repos.json"); // no need to check for !isOpen, just a waste of nanoseconds since the application wouldnt run without it opening and while the app is open it wont magically dissapear (i think)
    std::string repos(
        (std::istreambuf_iterator<char>(reposf)),
        std::istreambuf_iterator<char>()
    );
    json jrepos = json::parse(repos);

    json quiz = jrepos[multiplayer[code].Quiz];

    while (true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        times = times + 1;
        if (times == 30000)
            return; // can't have dead sessions waste my precious threads

        if (multiplayer[code].gameStarted)
            break;
    }

    for (int i = 0; i < multiplayer[code].rounds; i++) // basically a loop of all rounds
    {
        multiplayer[code].correctAnswer = quiz["quiz"][i]["correct"].get<int>();
        for (int i = 0; i < multiplayer[code].timePerQuestion; i++)
        {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            multiplayer[code].secondsLeft = multiplayer[code].timePerQuestion - i - 1;
        }

        for (auto& [username, voted] : multiplayer[code].voted) {
            voted = false;
        }
    }

    // honestly, this thread is only used for counting and resetting lol
}


int main()
{
    std::unordered_map<std::string, MultiplayerState> multiplayer;
    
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


    http.Post("/api/v1/quizzes/host", [jrepos, &multiplayer](const httplib::Request& req, httplib::Response& res) {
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
        
        MultiplayerState state = MultiplayerState();
        state.Quiz = name;
        state.rounds = jrepo["quiz"].size();
        
        multiplayer[code] = state;

        res.set_content(code, "text/plain");
        });

    http.Post("/api/v1/quizzes/join", [&multiplayer](const httplib::Request& req, httplib::Response& res) {
        json request         = json::parse(req.body);

        if (multiplayer.find(request["code"].get<std::string>()) == multiplayer.end()) // this also takes care of the body not including code because it will just return null, which isnt in multiplayer
        {
            res.status = 404;
            res.set_content("Match not found", "text/plain");
            return;
        }

        std::string username   = request["username"].get<std::string>();
        
        Avatars skin           = Avatars();
        skin.hat               = request["hat"].get<int>();
        skin.eyes              = request["eyes"].get<int>();
        skin.mouth             = request["mouth"].get<int>();
        skin.color             = request["color"].get<int>();

        MultiplayerState state = multiplayer[request["code"].get<std::string>()];

        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<> dis(0, 999999999);

        std::string authnum = std::to_string(dis(gen)); // authnum authenticates for the match-user to make sure no one pretends that he/she (or it) is the user

        state = addUser(state, skin, authnum, username);

        if (state.host.empty())
            state.host = username;

        multiplayer[request["code"].get<std::string>()] = state;

        res.set_content(authnum, "text/plain");
        });
    
    http.Get("/api/v1/quizzes/getMembers", [&multiplayer](const httplib::Request& req, httplib::Response& res) {
        std::string code = req.get_param_value("code");

        if (multiplayer.find(code) == multiplayer.end()) // this also takes care of the body not including code because it will just return null, which isnt in multiplayer
        {
            res.status = 404;
            res.set_content("Match not found", "text/plain");
            return;
        }

        json data = json::array();

        for (const auto& [name, avatar] : multiplayer[code].skins) {
            data.push_back({ { "name", name },{ "avatar",{ { "hat", avatar.hat },{ "color", avatar.color },{ "eyes", avatar.eyes },{ "mouth", avatar.mouth } } } });
        }

        res.set_content(data.dump(), "application/json");
        });

    http.Get("/api/v1/quizzes/plrstats", [&multiplayer](const httplib::Request& req, httplib::Response& res) {
        std::string code       = req.get_param_value("code");
        std::string authkey    = req.get_param_value("authkey");

        if (multiplayer.find(code) == multiplayer.end())
        {
            res.status = 404;
            res.set_content("Match not found", "text/plain");
            return;
        }

        json stat;

        MultiplayerState stats                               = multiplayer[code];
        std::string username                                 = stats.userAuth[authkey];
        std::string round                                    = std::to_string(stats.currentQuestion);
        std::string seconds                                  = std::to_string(stats.secondsLeft);
        std::vector<std::pair<std::string, int>> leaderboard = stats.leaderboard;
        int points;

        auto it = std::find_if(
            leaderboard.begin(),
            leaderboard.end(),
            [&](const auto& entry) {
                return entry.first == username;
            }
        );

        if (it         != leaderboard.end()) {
            points      = it->second;
        }

        stat["round"]   = round;
        stat["seconds"] = seconds;
        stat["points"]  = points;

        res.set_content(stat.dump(), "application/json");
        });

    http.Get("/api/v1/quizzes/leaderboard", [&multiplayer](const httplib::Request& req, httplib::Response& res) {
        std::string code = req.get_param_value("code");

        if (multiplayer.find(code) == multiplayer.end())
        {
            res.status = 404;
            res.set_content("Match not found", "text/plain");
            return;
        }

        MultiplayerState stats = multiplayer[code];
        std::vector<std::pair<std::string, int>> leaderboard = stats.leaderboard;

        std::sort(leaderboard.begin(), leaderboard.end(),
            [](const auto& a, const auto& b) {
                return a.second > b.second;
            });


        json top = json::array();
        for (int i = 0; i < std::min(5, (int)leaderboard.size()); i++) {
            top.push_back({
                { "username", leaderboard[i].first },
                { "points", leaderboard[i].second }
                });
        }

        res.set_content(top.dump(), "application/json");
        });

    http.Get("/api/v1/quizzes/vote", [&multiplayer](const httplib::Request& req, httplib::Response& res) {
        std::string code = req.get_param_value("code");
        std::string authkey = req.get_param_value("authkey");
        std::string selection = req.get_param_value("selection");

        if (multiplayer.find(code) == multiplayer.end())
        {
            res.status = 404;
            res.set_content("Match not found", "text/plain");
            return;
        }

        MultiplayerState& stats = multiplayer[code];
        auto& leaderboard       = stats.leaderboard;
        std::string username    = stats.userAuth[authkey];
        int vote                = std::stoi(selection);
        
        if (stats.voted[username])
        {
            res.status = 409;
            res.set_content("Player already voted", "text/plain");
            return;
        }

        auto it = std::find_if(leaderboard.begin(), leaderboard.end(),
            [&](const auto& p) { return p.first == username; });

        if (it != leaderboard.end()) {
            int points = it->second;
        }

        stats.voted[username] = true;
        if (vote == stats.correctAnswer)
        {
            for (auto& player : leaderboard) {
                if (player.first == username) {
                    player.second += 1;
                    break;
                }
            }

            res.set_content("correct", "text/plain");
        }
        else
            res.set_content("wrong", "text/plain");
        });

    http.Post("/api/v1/quizzes/start", [jrepos, &multiplayer](const httplib::Request& req, httplib::Response& res) {
        json request = json::parse(req.body);

        std::string code = request["code"].get<std::string>();
        std::string authkey = request["authkey"].get<std::string>();

        if (multiplayer.find(code) == multiplayer.end())
        {
            res.status = 404;
            res.set_content("Match not found", "text/plain");
            return;
        }


        MultiplayerState stats = multiplayer[code];
        multiplayer[code].gameStarted = true;

        std::string username = stats.userAuth[authkey];

        if (!(username == stats.host))
        {
            res.status = 401;
            res.set_content("Player is not host!", "text/plain");
            return;
        }

        std::thread t(roundworker, std::ref(multiplayer), code);

        t.detach();


        res.set_content(code, "text/plain");
        });

    http.Get("/api/v1/quizzes/getquestions", [jrepos, &multiplayer](const httplib::Request& req, httplib::Response& res) {
        std::string code = req.get_param_value("code");

        if (multiplayer.find(code) == multiplayer.end())
        {
            res.status = 404;
            res.set_content("Match not found", "text/plain");
            return;
        }

        MultiplayerState stats = multiplayer[code];
        std::string quiz = stats.Quiz;

        json jquiz = jrepos[quiz];
        json rspon = json::array();

        for (const auto& question : jquiz["quiz"]) {
            json info;

            info["question"] = question["question"];
            info["answers"] = question["answers"];

            rspon.push_back(info);
        }

        res.set_content(rspon.dump(), "application/json");
        });

    http.Get("/api/v1/quizzes/status", [repos, &multiplayer](const httplib::Request& req, httplib::Response& res) {
        std::string code = req.get_param_value("code");

        if (multiplayer.find(code) == multiplayer.end())
        {
            res.status = 404;
            res.set_content("Match not found", "text/plain");
            return;
        }

        MultiplayerState stats = multiplayer[code];
        std::string status = std::to_string(stats.gameStarted);

        res.set_content(status, "text/plain");
        });

    std::cout << "Running server on 0.0.0.0:8080\n";
    http.listen("0.0.0.0", 8080);

    return 1;
}