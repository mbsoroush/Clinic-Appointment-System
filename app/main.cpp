#include <filesystem>
#include <iostream>
#include <string_view>
#include <vector>

#include "clinic/cli.hpp"
#include "clinic/file_repository.hpp"

int main(int argc, char** argv) {
    std::vector<std::string_view> args;
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }

    std::filesystem::path data_file = "clinic-data.jsonl";
    if (args.size() >= 2 && args[0] == "--data") {
        data_file = std::string{args[1]};
        args.erase(args.begin(), args.begin() + 2);
    }

    clinic::FileRepository repository{data_file};
    return clinic::run_cli(args, repository, std::cin, std::cout, std::cerr);
}
