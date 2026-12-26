#pragma once

// Minimal wxString UTF-8 adapter for the pure buffer-helper contract test.
// This deliberately models only the wxWidgets API used by src/utf8_buffer.h;
// it does not replace or emulate the wxWidgets runtime.

#include <string>
#include <utility>

class wxScopedCharBuffer
{
  public:
    explicit wxScopedCharBuffer(std::string value) : m_value(std::move(value)) {}

    const char* data() const noexcept { return m_value.c_str(); }

  private:
    std::string m_value;
};

class wxString
{
  public:
    explicit wxString(const char* value) : m_utf8(value ? value : "") {}

    explicit wxString(std::string value) : m_utf8(std::move(value)) {}

    wxScopedCharBuffer utf8_str() const { return wxScopedCharBuffer(m_utf8); }

  private:
    std::string m_utf8;
};
