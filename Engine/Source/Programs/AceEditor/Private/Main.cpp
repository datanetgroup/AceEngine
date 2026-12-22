#include <EditorUI/Editor.h>
#include <Core/Diagnostics.h>

#include <iostream>

int main(int argc, char** argv)
{
    try
    {
        Ace::Edit::Project project;
        Ace::Edit::BindProject(project);
        std::vector<std::string> arguments(argv + 1, argv + argc);
        return Ace::Edit::Run(project, argv[0], arguments);
    }
    catch (const std::exception& error)
    {
        Ace::Log(Ace::LogLevel::Error, "AceEditor", error.what());
        return 1;
    }
}
