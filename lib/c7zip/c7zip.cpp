#include "c7zip.h"

#include <7zip/CPP/Common/MyInitGuid.h>
#include <7zip/CPP/Common/StdOutStream.h>
#include <7zip/CPP/Common/UTFConvert.h>

#include <7zip/CPP/7zip/UI/Common/Extract.h>
#include <7zip/CPP/7zip/UI/Common/LoadCodecs.h>
#include <7zip/CPP/7zip/UI/Console/ExtractCallbackConsole.h>

#include <mutex>

#define PFX "c7zip"

CREATE_CODECS_OBJECT

CStdOutStream* g_StdStream = &g_StdOut;
CStdOutStream* g_ErrStream = &g_StdErr;

// CExtractCallbackConsole is final, so wrap it: intercept progress / current file
// and forward everything to the console callback. Other interfaces requested via
// QueryInterface (IFolderArchiveExtractCallback2, ICryptoGetTextPassword, ...)
// are delegated to the console callback as well.
class C7zipExtractCallbackProxy final : public IFolderArchiveExtractCallback,
                                        public CMyUnknownImp {
    Z7_COM_ADDREF_RELEASE

private:
    CMyComPtr<IFolderArchiveExtractCallback> _inner;
    c7zip_extract_cb_t _callback;
    void* _context;

    std::mutex _mutex;
    bool _cancelled = false;
    UInt64 _total = 0;
    UInt64 _completed = 0;
    UInt64 _reported_completed = (UInt64)-1; // Ensures first report goes through
    UInt64 _reported_total = (UInt64)-1;
    AString _file;

    // Call with _mutex held. Only reports if total is known (non-zero) and
    // completed or total changed since last report. Once cancelled, stays cancelled.
    HRESULT report(HRESULT res) {
        if(!_cancelled && _total != 0 &&
           (_completed != _reported_completed || _total != _reported_total)) {
            _reported_completed = _completed;
            _reported_total = _total;
            if(!_callback(_completed, _total, _file.Ptr(), _context)) {
                _cancelled = true;
            }
        }
        return _cancelled ? E_ABORT : res;
    }

public:
    C7zipExtractCallbackProxy(
        IFolderArchiveExtractCallback* inner,
        c7zip_extract_cb_t callback,
        void* context)
        : _inner(inner)
        , _callback(callback)
        , _context(context) {
    }

    STDMETHOD(QueryInterface)(REFGUID iid, void** out_object) throw() override {
        *out_object = NULL;
        if(iid == IID_IUnknown || iid == IID_IFolderArchiveExtractCallback) {
            *out_object = static_cast<IFolderArchiveExtractCallback*>(this);
            AddRef();
            return S_OK;
        }
        return _inner->QueryInterface(iid, out_object);
    }

    // IProgress
    Z7_COM7F_IMF(SetTotal(UInt64 total)) override {
        HRESULT res = _inner->SetTotal(total);
        std::lock_guard<std::mutex> lock(_mutex);
        _total = total;
        return report(res);
    }

    Z7_COM7F_IMF(SetCompleted(const UInt64* completed)) override {
        HRESULT res = _inner->SetCompleted(completed);
        std::lock_guard<std::mutex> lock(_mutex);
        if(completed) {
            _completed = *completed;
            return report(res);
        }
        return _cancelled ? E_ABORT : res;
    }

    // IFolderArchiveExtractCallback
    Z7_COM7F_IMF(AskOverwrite(
        const wchar_t* exist_name,
        const FILETIME* exist_time,
        const UInt64* exist_size,
        const wchar_t* new_name,
        const FILETIME* new_time,
        const UInt64* new_size,
        Int32* answer))
    override {
        return _inner->AskOverwrite(
            exist_name,
            exist_time,
            exist_size,
            new_name,
            new_time,
            new_size,
            answer);
    }

    Z7_COM7F_IMF(PrepareOperation(
        const wchar_t* name,
        Int32 is_folder,
        Int32 ask_extract_mode,
        const UInt64* position))
    override {
        HRESULT res = _inner->PrepareOperation(name, is_folder, ask_extract_mode, position);
        std::lock_guard<std::mutex> lock(_mutex);
        ConvertUnicodeToUTF8(UString(name ? name : L""), _file);
        return report(res);
    }

    Z7_COM7F_IMF(MessageError(const wchar_t* message)) override {
        return _inner->MessageError(message);
    }

    Z7_COM7F_IMF(SetOperationResult(Int32 op_res, Int32 encrypted)) override {
        return _inner->SetOperationResult(op_res, encrypted);
    }
};

// Constructing from char* only widens each byte
static UString c7zip_ustring(const char* utf8) {
    UString out;
    ConvertUTF8ToUnicode(AString(utf8), out);
    return out;
}

bool c7zip_extract(
    const char* archive,
    const char* output,
    c7zip_extract_cb_t cb,
    void* ctx,
    m_string_ptr error) {
    plat_assert(archive);
    plat_assert(output);
    plat_assert(error);

    // Extractions can run on several threads at once
    static std::mutex codecs_mutex;
    std::unique_lock<std::mutex> codecs_lock(codecs_mutex);
    static bool codecs_loaded = false;
    if(!codecs_loaded) {
        PLAT_LOG_T(PFX, "Loading codecs...");
        if(codecs->Load() != S_OK) {
            m_string_set_cstr(error, "Could not load 7-Zip codecs");
            PLAT_LOG_E(PFX, "Could not load 7-Zip codecs");
            return false;
        }
        if(codecs->Formats.Size() == 0) {
            m_string_set_cstr(error, "No codecs available, is 7zip linked correctly?");
            PLAT_LOG_E(PFX, "No codecs available, is 7zip linked correctly?");
            return false;
        }
        codecs_loaded = true;
        PLAT_LOG_T(
            PFX,
            "Loaded %d codec%s:",
            codecs->Formats.Size(),
            codecs->Formats.Size() == 1 ? "" : "s");
        for(int i = 0; i < codecs->Formats.Size(); i++) {
            PLAT_LOG_T(PFX, "- %ls", codecs->Formats[i].Name.Ptr());
        }
    }

    codecs_lock.unlock();

    PLAT_LOG_I(PFX, "Extracting '%s' to '%s'", archive, output);

    CObjectVector<COpenType> types;
    CIntVector excluded_formats;
    NWildcard::CCensorNode wildcard_censor;
    wildcard_censor.Add_Wildcard();

    UStringVector archive_paths;
    UStringVector archive_paths_full;
    archive_paths.Add(c7zip_ustring(archive));
    archive_paths_full.Add(c7zip_ustring(archive));

    CExtractOptions options;
    options.YesToAll = true;
    options.OverwriteMode = NExtract::NOverwriteMode::kOverwrite;
    options.OverwriteMode_Force = true;
    options.OutputDir = us2fs(c7zip_ustring(output));

    CExtractCallbackConsole* console = new CExtractCallbackConsole;
    CMyComPtr<IFolderArchiveExtractCallback> console_ref(console);
    // No stdout, like 7-Zip's own -so mode, errors still go to stderr
    console->Init(NULL, g_ErrStream, NULL, true);
    console->LogLevel = 0;

    CMyComPtr<IFolderArchiveExtractCallback> fae_callback(console);
    if(cb) {
        fae_callback = new C7zipExtractCallbackProxy(console, cb, ctx);
    }

    IHashCalc* hash = NULL;
    UString error_message;
    CDecompressStat stat;

    int32_t res = Extract(
        codecs,
        types,
        excluded_formats,
        archive_paths,
        archive_paths_full,
        wildcard_censor,
        options,
        console,
        console,
        fae_callback,
        hash,
        error_message,
        stat);
    console->ClosePercents();

    if(res == E_ABORT) {
        m_string_set_cstr(error, "Extraction cancelled");
        return false;
    }

    if(res != S_OK || !error_message.IsEmpty()) {
        if(!error_message.IsEmpty()) {
            m_string_printf(error, "%ls", error_message.Ptr());
        } else {
            m_string_printf(error, "Unknown error : code=%d", res);
        }
        return false;
    }

    // Extract() succeeds even when the archive can't be opened or files fail, the console counts
    // those instead
    if(console->NumCantOpenArcs != 0) {
        m_string_set_cstr(error, "Can not open the file as archive");
        return false;
    }
    if(console->NumArcsWithError != 0 || console->NumOpenArcErrors != 0 ||
       console->NumFileErrors != 0) {
        m_string_set_cstr(error, "There are errors in the archive");
        return false;
    }

    return true;
}
