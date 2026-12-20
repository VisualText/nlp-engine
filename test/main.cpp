#include "lite/nlp_engine.h"
#include "lite/vtrun.h"     // Include NLP++ runtime manager.   // 09/25/20 AM.

#ifdef LINUX
#include <unistd.h>
#define GetCurrentDir getcwd
#else
#include <direct.h>
#define GetCurrentDir _getcwd
#endif
#include<iostream>
#include<fstream>

// test-nlp <compiled analyzer folder> <library>...
// Closing an analyzer must unload its compiled library, and those of the
// analyzers it calls (#865). Windows refuses to open a loaded library for
// writing, so if one can't be opened after the close, it is still loaded.
static int testUnload(_TCHAR *workingFolder, int argc, _TCHAR *argv[])
{
    std::string expected;
    for (int cycle = 0; cycle < 3; ++cycle) {
        NLP_ENGINE *engine = new NLP_ENGINE(workingFolder);
        std::istringstream in("The red sky. A green apple.\n");
        std::ostringstream out;
        if (engine->analyze(argv[1],&in,&out,false,false,false,true) < 0) {
            std::_t_cout << _T("FAIL: the analyzer did not run, cycle ") << cycle << std::endl;
            return 1;
        }
        if (cycle == 0)
            expected = out.str();
        else if (out.str() != expected) {
            std::_t_cout << _T("FAIL: output changed after a reload, cycle ") << cycle << std::endl;
            return 1;
        }
#ifndef LINUX
        for (int i = 2; i < argc; ++i)
            if (std::fstream(argv[i], std::ios::in | std::ios::out | std::ios::binary).good()) {
                std::_t_cout << _T("FAIL: not loaded while in use: ") << argv[i] << std::endl;
                return 1;
            }
#endif
        // The analyzers it called stay loaded until the engine is closed.
        delete engine;
        for (int i = 2; i < argc; ++i)
            if (!std::fstream(argv[i], std::ios::in | std::ios::out | std::ios::binary).good()) {
                std::_t_cout << _T("FAIL: still loaded after close: ") << argv[i] << std::endl;
                return 1;
            }
    }
    std::_t_cout << _T("ok") << std::endl;
    return 0;
}

#ifdef LINUX
int main(
#else
int _tmain( // 09/23/20 AM.
#endif
   int argc,
   _TCHAR *argv[],
   _TCHAR *envp[]
   )
{
    // Analyzers from the analyzers/ submodule. "taiparse" was renamed
    // parse-en-us and "noop" never shipped, so this program used to analyze
    // two missing analyzers and still print "ok" (#484). The missing one is
    // now deliberate: it must fail cleanly, not crash or report success.
    _TCHAR anaParse[1001];
    _TCHAR anaMissing[1001];
    _TCHAR workingFolder[1001];

    _stprintf(anaParse,"%s",_T("parse-en-us"));
    _stprintf(anaMissing,"%s",_T("no-such-analyzer"));
    _stprintf(workingFolder,"%s",_T("./"));
    int failures = 0;

    std::_t_cout << _T("[Create runtime manager.]") << std::endl;
    // Bound by the buffer, not FILENAME_MAX (4096 on Linux).
    GetCurrentDir(workingFolder, sizeof(workingFolder));
    std::string current_working_dir(workingFolder);
    if (argc > 2)
        return testUnload(workingFolder, argc, argv);
    NLP_ENGINE *nlpEngine = new NLP_ENGINE(workingFolder);

    char *str = 
"LOS ANGELES (NWI) - The No. 1 text analysis company Text "
"Analysis International Inc. (TAI) has bought the American "
"Medical Records Processing (AMRP) for more than $130 "
"million dollars. Avi Meyers, CEO and president of TAI, "
"said on Friday that they bought the Los Angeles-based AMRP "
"for $120 million in cash and $14.3 million in assumed debt."
"\n"
"Founded in 1972, AMRP is the largest text processing firm "
"in the country for medical records and journals and has "
"been using TAI's VisualText technology almost exclusively "
"for 3 years."
"\n"
"The sale of the medical records processing company for more "
"than $134.3 million is above analysts' predictions but is "
"not surprising given TAI's strong position in the market "
"place."
"\n"
"In 2006 alone, TAI has acquired MD Files, New Hampshire "
"Medical Inc., and Carezani Med Company of Maryland for a "
"total of 160 million dollars."
"\n"
"With this last purchase, TAI has substantially strengthened "
"its hold on the medical text processing field and hopes to "
"centralize the processing of medical records nationally."
"\n"
"With its latest purchase of the medical records processing "
"company, TAI's stock is up 4% from $58.33 a share to "
"$60.66."
"\n"
"TAI's stock has recently remained steady due to its lawsuit "
"with MiasmaCraft whose text processing IDE Miasma-Text bears "
"a striking resemblance to TAI's VisualText."
"\n"
"TAI is vigorously defending its patent on VisualText, "
"NLP++, and the Conceptual Grammar."
"\n"
"More than they know.";

    std::istringstream ssi1(str);
    std::ostringstream sso1;
    std::_t_cout << _T("[analyzer: ") << anaParse << _T("]") << std::endl;
    std::_t_cout << _T("[input: ") << ssi1.str() << _T("]") << std::endl;
    if (nlpEngine->analyze(anaParse,&ssi1,&sso1) < 0) {
        std::_t_cout << _T("[FAIL: ") << anaParse << _T(" did not run]") << std::endl;
        ++failures;
    }
    std::_t_cout << _T("[output: ") << sso1.str() << _T("]") << std::endl;
    std::_t_cout << _T("[end: ") << anaParse << _T("]") << std::endl;

    std::istringstream ssi3("Strstream test.");
    std::ostringstream sso3;
    std::_t_cout << _T("[analyzer: ") << anaMissing << _T(" (expected to fail)]") << std::endl;
    if (nlpEngine->analyze(anaMissing,&ssi3,&sso3) >= 0) {
        std::_t_cout << _T("[FAIL: a missing analyzer reported success]") << std::endl;
        ++failures;
    }

    // Two engines open in one process (#791): closing one must leave the
    // other working. Each engine set the process-wide string table only when
    // made, so an analyzer loaded by the first engine after a second was made
    // kept its names in the second's table, and closing the second left the
    // first crashing or producing nothing.
    NLP_ENGINE *first = new NLP_ENGINE(workingFolder);
    for (int cycle = 0; cycle < 3; ++cycle) {
        NLP_ENGINE *second = new NLP_ENGINE(workingFolder);
        std::istringstream ssi4("A second engine.");
        std::ostringstream sso4;
        second->analyze(anaParse,&ssi4,&sso4);
        std::istringstream ssi5("Hello world!");
        std::ostringstream sso5;
        first->analyze(anaParse,&ssi5,&sso5);		// Loads while second is newest.
        second->close();
        delete second;
        std::istringstream ssi6("Hello again.");
        std::ostringstream sso6;
        if (first->analyze(anaParse,&ssi6,&sso6) < 0 || sso6.str().empty()) {
            std::_t_cout << _T("[FAIL: an engine broken after closing another (#791), cycle ")
                         << cycle << _T("]") << std::endl;
            ++failures;
            break;
        }
    }
    first->close();
    delete first;
    std::_t_cout << _T("[two engines: ok unless FAIL above]") << std::endl;

    delete nlpEngine;
    std::_t_cout << (failures ? _T("FAILED") : _T("ok")) << std::endl;
    return failures ? 1 : 0;
}
