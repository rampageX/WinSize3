#pragma once
#include <memory>
#include <vector>
#include <map>
#include <string>
#include <algorithm>
#include "third_party/rapidxml/rapidxml.hpp"

// Compatibility layer for the subset of the upstream private XML API used here.
// RapidXML accepts the legacy resolution element names (e.g. 1920x1080).
class CXMLNode {
  friend class CXML;
  friend class CXMLNodeIterator;
  CXMLNode* parent = nullptr;
  CStringA name;
  std::vector<std::unique_ptr<CXMLNode>> children;
  std::map<std::string, CStringA> attributes;
public:
  CStringA Data;
  void SetName(LPCSTR value) { name = value; }
  CXMLNode* FindByPath(LPCSTR key) {
    for (auto& child : children)
      if (child->name == key) return child.get();
    return nullptr;
  }
  CXMLNode* AddChild(LPCSTR key, LPCSTR value = "") {
    auto child = std::make_unique<CXMLNode>();
    child->parent = this;
    child->name = key;
    child->Data = value;
    auto* result = child.get();
    children.push_back(std::move(child));
    return result;
  }
  CXMLNode* AddChild(LPCSTR key, int value) {
    CStringA text;
    text.Format("%d", value);
    return AddChild(key, text);
  }
  void SetProperty(LPCSTR key, LPCSTR value) { attributes[key] = value; }
  void SetProperty(LPCSTR key, LPARAM value) {
    CStringA text;
    text.Format("%I64d", static_cast<__int64>(value));
    SetProperty(key, text);
  }
  LPCSTR Property(LPCSTR key) const {
    auto it = attributes.find(key);
    return it == attributes.end() ? "" : it->second.GetString();
  }
  LPCSTR operator[](LPCSTR key) {
    auto* child = FindByPath(key);
    return child ? child->Data.GetString() : "";
  }
  int asInt() const { return atoi(Data); }
  void Delete() {
    if (!parent) return;
    auto& siblings = parent->children;
    auto it = std::find_if(siblings.begin(), siblings.end(),
      [this](const std::unique_ptr<CXMLNode>& p) { return p.get() == this; });
    if (it != siblings.end()) siblings.erase(it);
  }
};
class CXMLNodeIterator {
  CXMLNode* parent;
  size_t index = 0;
public:
  explicit CXMLNodeIterator(CXMLNode* p) : parent(p) {}
  explicit operator bool() const { return parent && index < parent->children.size(); }
  CXMLNode* operator->() const { return parent->children[index].get(); }
  CXMLNode& operator*() const { return *parent->children[index]; }
  void NextChild() { ++index; }
};

class CXML {
  bool blocked = false;
  bool utf8 = false;
  bool bom = false;
  static bool Decode(const char* data, bool utf8, CStringA& out) {
    if (!utf8) { out = data; return true; }
    if (!*data) { out.Empty(); return true; }
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, -1, nullptr, 0);
    if (!n) return false;
    std::vector<wchar_t> wide(n);
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, -1, wide.data(), n)) return false;
    if (GetACP() == CP_UTF8) { out = data; return true; }
    BOOL replaced = FALSE;
    int m = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide.data(), -1,
      nullptr, 0, nullptr, &replaced);
    if (!m || replaced) return false;
    std::vector<char> ansi(m);
    if (!WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide.data(), -1,
      ansi.data(), m, nullptr, &replaced) || replaced) return false;
    out = ansi.data();
    return true;
  }
  bool Import(rapidxml::xml_node<char>* source, CXMLNode& target, unsigned depth) {
    if (depth > 64 || !Decode(source->name(), utf8, target.name)) return false;
    target.children.clear();
    target.attributes.clear();
    target.Data.Empty();
    bool hasElements = false, hasText = false;
    for (auto* child = source->first_node(); child; child = child->next_sibling()) {
      if (child->type() == rapidxml::node_element) {
        hasElements = true;
        auto* node = target.AddChild("");
        if (!Import(child, *node, depth + 1)) return false;
      } else if (child->type() == rapidxml::node_data || child->type() == rapidxml::node_cdata) {
        CStringA piece;
        if (!Decode(child->value(), utf8, piece)) return false;
        target.Data += piece;
        CStringA trimmed = piece;
        trimmed.Trim();
        if (!trimmed.IsEmpty()) hasText = true;
      } else if (child->type() != rapidxml::node_comment) return false;
    }
    // This application uses either nested elements or leaf text, not mixed content.
    if (hasElements) {
      if (hasText) return false;
      target.Data.Empty();
    }
    for (auto* attr = source->first_attribute(); attr; attr = attr->next_attribute()) {
      CStringA key, value;
      if (!Decode(attr->name(), utf8, key) || !Decode(attr->value(), utf8, value)) return false;
      auto result = target.attributes.emplace(key.GetString(), value);
      if (!result.second) return false;
    }
    return true;
  }
  static std::string Escape(const CStringA& value) {
    std::string result;
    for (int i = 0; i < value.GetLength(); ++i) {
      switch (value[i]) {
      case '&': result += "&amp;"; break;
      case '<': result += "&lt;"; break;
      case '>': result += "&gt;"; break;
      case '"': result += "&quot;"; break;
      case '\'': result += "&apos;"; break;
      default: result += value[i]; break;
      }
    }
    return result;
  }
  static void WriteNode(const CXMLNode& node, std::string& output, unsigned depth) {
    std::string indent(depth * 2, ' ');
    output += indent + "<" + node.name.GetString();
    for (const auto& attr : node.attributes)
      output += " " + attr.first + "=\"" + Escape(attr.second) + "\"";
    output += ">";
    if (!node.children.empty()) {
      output += "\r\n";
      for (const auto& child : node.children) WriteNode(*child, output, depth + 1);
      output += indent;
    } else output += Escape(node.Data);
    output += std::string("</") + node.name.GetString() + ">\r\n";
  }
public:
  CXMLNode Root;
  bool Open(LPCSTR path) {
    Root.children.clear(); Root.attributes.clear(); Root.Data.Empty();
    Root.SetName("WinSize3");
    blocked = true; bom = utf8 = false;
    DWORD attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES) {
      DWORD err = GetLastError();
      blocked = err != ERROR_FILE_NOT_FOUND && err != ERROR_PATH_NOT_FOUND;
      return false;
    }
    try {
      CFile file(path, CFile::modeRead | CFile::shareDenyWrite);
      ULONGLONG length = file.GetLength();
      if (!length || length > 16 * 1024 * 1024) return false;
      std::vector<char> buffer(static_cast<size_t>(length) + 1, 0);
      if (file.Read(buffer.data(), static_cast<UINT>(length)) != length ||
          memchr(buffer.data(), 0, static_cast<size_t>(length))) return false;
      bom = length >= 3 && !memcmp(buffer.data(), "\xEF\xBB\xBF", 3);
      char* start = buffer.data() + (bom ? 3 : 0);
      std::string header(start, (std::min)(strlen(start), size_t(256)));
      for (auto& ch : header) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
      auto declarationEnd = header.find("?>");
      utf8 = bom || (header.find("<?xml") == 0 && declarationEnd != std::string::npos &&
        header.substr(0, declarationEnd).find("utf-8") != std::string::npos);
      rapidxml::xml_document<char> doc;
      constexpr int flags = rapidxml::parse_validate_closing_tags | rapidxml::parse_comment_nodes |
        rapidxml::parse_declaration_node | rapidxml::parse_doctype_node | rapidxml::parse_pi_nodes;
      if (utf8) doc.parse<flags>(start);
      else doc.parse<flags | rapidxml::parse_no_utf8>(start);
      rapidxml::xml_node<char>* root = nullptr;
      for (auto* node = doc.first_node(); node; node = node->next_sibling()) {
        if (node->type() == rapidxml::node_element) {
          if (root) return false;
          root = node;
        } else if (node->type() != rapidxml::node_declaration && node->type() != rapidxml::node_comment)
          return false;
      }
      if (!root || strcmp(root->name(), "WinSize3") || !Import(root, Root, 0)) {
        Root.children.clear();
        return false;
      }
      blocked = false;
      return true;
    } catch (CFileException* e) { e->Delete(); }
      catch (const rapidxml::parse_error&) {}
    Root.children.clear();
    return false;
  }

  bool Save(LPCSTR path) {
    if (blocked) return false;
    std::string output;
    WriteNode(Root, output, 0);
    if (utf8) {
      int n = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, output.c_str(), -1, nullptr, 0);
      if (!n) return false;
      std::vector<wchar_t> wide(n);
      if (!MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, output.c_str(), -1, wide.data(), n)) return false;
      int m = WideCharToMultiByte(CP_UTF8, 0, wide.data(), -1, nullptr, 0, nullptr, nullptr);
      if (!m) return false;
      std::vector<char> bytes(m);
      if (!WideCharToMultiByte(CP_UTF8, 0, wide.data(), -1, bytes.data(), m, nullptr, nullptr)) return false;
      output = std::string(bom ? "\xEF\xBB\xBF" : "") +
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n" + bytes.data();
    }
    CStringA tmp = CStringA(path) + ".tmp";
    CStringA backup = CStringA(path) + ".pre-fork.bak";
    try {
      CFile file(tmp, CFile::modeCreate | CFile::modeWrite | CFile::shareExclusive);
      file.Write(output.data(), static_cast<UINT>(output.size()));
      file.Flush();
      file.Close();
    } catch (CFileException* e) { e->Delete(); DeleteFileA(tmp); return false; }
    // Back up the original once; never replace an existing unreadable configuration.
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES &&
        !CopyFileA(path, backup, TRUE) && GetLastError() != ERROR_FILE_EXISTS) {
      DeleteFileA(tmp); return false;
    }
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
      DeleteFileA(tmp); return false;
    }
    return true;
  }
};
