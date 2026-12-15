#include <api/api_client.h>
#include <api/common/commands/editor_commands.pb.h>
#include <api/common/envelope.pb.h>
#include <api/schematic/schematic_commands.pb.h>
#include <wx/init.h>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace
{
constexpr const char* kTargetNetName = "KUA_XPROBE_NET";

bool is_api_socket(const std::filesystem::path& path)
{
    const std::string name = path.filename().string();
    return name == "api.sock" || (name.starts_with("api-") && path.extension() == ".sock");
}

void print_error(const std::string& socket, const std::string& stage, const std::string& message)
{
    std::cout << "live-api-netlist-probe|socket=" << socket << "|stage=" << stage << "|error=" << message << '\n';
}

bool probe_socket(const std::filesystem::path& socket, bool* saw_schematic_document)
{
    // GetSchematicNetlist may rebuild connectivity; run outside KiCad and record that caveat.
    const std::string socket_url = "ipc://" + socket.string();
    KICAD_API_CLIENT client(10000, true);

    if (!client.Connect(wxString::FromUTF8(socket_url.c_str())))
        return false;

    kiapi::common::commands::GetOpenDocuments open_request;
    open_request.set_type(kiapi::common::types::DOCTYPE_SCHEMATIC);

    kiapi::common::ApiResponse open_response;
    if (!client.Send(open_request, open_response, "kua-live-netlist-probe"))
    {
        print_error(socket.string(), "get-open-documents", client.GetLastError().ToStdString());
        return false;
    }

    if (open_response.status().status() != kiapi::common::AS_OK)
        return false;

    kiapi::common::commands::GetOpenDocumentsResponse open_documents;
    if (!open_response.message().UnpackTo(&open_documents))
    {
        print_error(socket.string(), "unpack-open-documents", "response type was not GetOpenDocumentsResponse");
        return false;
    }

    for (const auto& document : open_documents.documents())
    {
        if (document.type() != kiapi::common::types::DOCTYPE_SCHEMATIC)
            continue;

        *saw_schematic_document = true;

        kiapi::schematic::commands::GetSchematicNetlist netlist_request;
        netlist_request.mutable_document()->CopyFrom(document);

        kiapi::common::ApiResponse netlist_response;
        if (!client.Send(netlist_request, netlist_response, "kua-live-netlist-probe"))
        {
            print_error(socket.string(), "get-schematic-netlist", client.GetLastError().ToStdString());
            return false;
        }

        if (netlist_response.status().status() != kiapi::common::AS_OK)
        {
            print_error(socket.string(), "get-schematic-netlist",
                        "status=" + std::to_string(static_cast<int>(netlist_response.status().status())) +
                        "|message=" + netlist_response.status().error_message());
            return false;
        }

        kiapi::schematic::commands::SchematicNetlistResponse netlist;
        if (!netlist_response.message().UnpackTo(&netlist))
        {
            print_error(socket.string(), "unpack-schematic-netlist",
                        "response type was not SchematicNetlistResponse");
            return false;
        }

        for (const auto& net : netlist.nets())
        {
            if (net.name() != kTargetNetName)
                continue;

            int item_count = 0;
            for (const auto& sheet : net.sheets())
                item_count += sheet.items_size();

            // The native handler may call RebuildConnectivity() when the new engine is enabled.
            std::cout << "live-api-netlist-probe|socket=" << socket.string()
                      << "|project=" << document.project().name()
                      << "|project_path=" << document.project().path()
                      << "|net=" << net.name()
                      << "|present=1|sheets=" << net.sheets_size()
                      << "|items=" << item_count
                      << "|query_may_rebuild_connectivity=1" << '\n';
            return true;
        }

        std::cout << "live-api-netlist-probe|socket=" << socket.string()
                  << "|project=" << document.project().name()
                  << "|project_path=" << document.project().path()
                  << "|net=" << kTargetNetName
                  << "|present=0|nets=" << netlist.nets_size()
                  << "|query_may_rebuild_connectivity=1" << '\n';
        return false;
    }

    return false;
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "usage: kua_live_schematic_netlist_probe <socket-directory>\n";
        return 64;
    }

    wxInitializer initializer;
    if (!initializer)
    {
        std::cerr << "wxWidgets initialization failed\n";
        return 65;
    }

    const std::filesystem::path socket_directory(argv[1]);
    if (!std::filesystem::is_directory(socket_directory))
    {
        std::cerr << "API socket directory does not exist: " << socket_directory << '\n';
        return 66;
    }

    std::vector<std::filesystem::path> sockets;
    for (const auto& entry : std::filesystem::directory_iterator(socket_directory))
    {
        if (is_api_socket(entry.path()))
            sockets.push_back(entry.path());
    }

    std::sort(sockets.begin(), sockets.end(), [](const auto& left, const auto& right) {
        if (left.filename() == right.filename())
            return false;
        if (left.filename() == "api.sock")
            return true;
        if (right.filename() == "api.sock")
            return false;
        return left.filename().string() < right.filename().string();
    });

    bool saw_schematic_document = false;
    for (const auto& socket : sockets)
    {
        if (probe_socket(socket, &saw_schematic_document))
            return 0;
    }

    if (saw_schematic_document)
        return 10; // Eeschema answered, but the live netlist did not contain the target net.

    std::cout << "live-api-netlist-probe|present=unknown|reason=no-schematic-api-response|"
              << "socket_candidates=" << sockets.size() << '\n';
    return 11;
}
