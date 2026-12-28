#ifndef FS_UTILS_IO_CONFIGFILE_H
#define FS_UTILS_IO_CONFIGFILE_H

#include <cctype>
#include <iosfwd>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

/*!
 * \brief Reader/writer for the "key = value" configuration files used by
 * Revolt (user.conf, language files...).
 *
 * Format:
 *   - one "key = value" pair per line;
 *   - a '#' starts a comment that runs to the end of the line;
 *   - whitespace around the key and the value is ignored;
 *   - the value keeps its inner whitespace and any '=' characters.
 *   - an indented non-blank line without an '=' continues the previous
 *     value; the pieces are joined with '\n' (used to wrap long strings in
 *     the language files). A blank line or a comment-only line ends it.
 *
 * Values are read with read<T>() or readInto<T>(). A missing key either
 * throws (read without a default) or falls back to the supplied default
 * value. A value that cannot be parsed as T is treated the same way: the
 * defaulted forms fall back, and the non-defaulted read() throws
 * std::invalid_argument. This keeps a malformed user.conf from aborting startup. add() updates an existing key in place, preserving the rest of the
 * file (including comments), or appends the key at the end.
 *
 * Supported value types are std::string, bool and the arithmetic types.
 */
class ConfigFile {
public:
    ConfigFile();
    explicit ConfigFile(const std::string &filename);

    //! Returns the value for key, or defaultValue if the key is absent or its
    //! value cannot be parsed as T.
    template <typename T>
    T read(const std::string &key, const T &defaultValue) const {
        auto it = values_.find(key);
        if (it == values_.end()) {
            return defaultValue;
        }
        T value;
        return tryFromText<T>(it->second, value) ? value : defaultValue;
    }

    //! Returns the value for key. Throws std::out_of_range if it is absent and
    //! std::invalid_argument if its value cannot be parsed as T.
    template <typename T>
    T read(const std::string &key) const {
        auto it = values_.find(key);
        if (it == values_.end()) {
            throw std::out_of_range("ConfigFile: missing key: " + key);
        }
        T value;
        if (!tryFromText<T>(it->second, value)) {
            throw std::invalid_argument("ConfigFile: invalid value for key: " + key);
        }
        return value;
    }

    //! Assigns the value for key to var. Returns true if the key was found and
    //! parsed; var is left untouched otherwise.
    template <typename T>
    bool readInto(T &var, const std::string &key) const {
        auto it = values_.find(key);
        if (it == values_.end()) {
            return false;
        }
        return tryFromText<T>(it->second, var);
    }

    //! Assigns the value for key, or defaultValue if absent/unparseable.
    //! Returns true only when a valid value was found.
    template <typename T>
    bool readInto(T &var, const std::string &key, const T &defaultValue) const {
        auto it = values_.find(key);
        if (it == values_.end() || !tryFromText<T>(it->second, var)) {
            var = defaultValue;
            return false;
        }
        return true;
    }

    //! Sets key to value, updating its line in place or appending a new one.
    template <typename T>
    void add(const std::string &key, const T &value) {
        setValue(trim(key), toText(value));
    }

    //! Returns true when key is present in the file.
    bool keyExists(const std::string &key) const;

    //! Removes key and the line it was read from.
    void remove(const std::string &key);

private:
    //! Parses "key = value" lines from the stream.
    void parse(std::istream &in);

    //! Stores value under key, rewriting its line if it already exists.
    void setValue(const std::string &key, const std::string &value);

    //! Converts a value to its textual representation.
    template <typename T>
    static std::string toText(const T &value);

    //! Converts a string to the requested type.
    template <typename T>
    static T fromText(const std::string &text);

    //! Parses text into out, returning false (and leaving out untouched) when it
    //! is not a valid T. Used to keep malformed values from aborting startup.
    template <typename T>
    static bool tryFromText(const std::string &text, T &out) {
        try {
            out = fromText<T>(text);
            return true;
        } catch (...) {
            return false;
        }
    }

    //! Strips leading and trailing whitespace.
    static std::string trim(const std::string &text);

    //! All lines of the file, kept verbatim so comments survive a rewrite.
    std::vector<std::string> lines_;
    //! Parsed key/value pairs.
    std::unordered_map<std::string, std::string> values_;
    //! Index of the line each key was read from.
    std::unordered_map<std::string, std::size_t> lineIndex_;

    friend std::ostream &operator<<(std::ostream &os, const ConfigFile &config);
    friend std::istream &operator>>(std::istream &is, ConfigFile &config);
};

//! Writes every line of the configuration file to the stream.
std::ostream &operator<<(std::ostream &os, const ConfigFile &config);

//! Reads the configuration file from the stream, replacing its content.
std::istream &operator>>(std::istream &is, ConfigFile &config);


template <typename T>
std::string ConfigFile::toText(const T &value) {
    if constexpr (std::is_same_v<T, bool>) {
        return value ? "true" : "false";
    } else if constexpr (std::is_same_v<T, std::string>) {
        return value;
    } else {
        std::ostringstream out;
        out << value;
        return out.str();
    }
}


template <typename T>
T ConfigFile::fromText(const std::string &text) {
    if constexpr (std::is_same_v<T, std::string>) {
        return text;
    } else if constexpr (std::is_same_v<T, bool>) {
        // Truthy unless explicitly one of the false spellings.
        std::string lower;
        lower.reserve(text.size());
        for (char c : text) {
            lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        }
        return !(lower.empty() || lower == "false" || lower == "f" ||
                 lower == "no" || lower == "n" || lower == "0" || lower == "none");
    } else if constexpr (std::is_floating_point_v<T>) {
        return static_cast<T>(std::stod(text));
    } else if constexpr (std::is_signed_v<T>) {
        return static_cast<T>(std::stoll(text));
    } else {
        return static_cast<T>(std::stoull(text));
    }
}

#endif // FS_UTILS_IO_CONFIGFILE_H
