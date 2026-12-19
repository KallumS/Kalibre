// kf::XmlElement, parseXML, kf::ValueTree and kf::json (decision 0194, layer 5 of stage 3),
// on their own: the bytes JUCE's write, worked out from JUCE's code. Against JUCE's
// itself, on random trees: Tests/App/TestOwnXml.cpp.
#include "Check.h"
#include "Json.h"
#include "Tree.h"
#include "XmlElement.h"

#include <cmath>
#include <string>

using namespace kf;

namespace
{
// A copy: CHECK_EQ holds a reference, and a temporary String's text would be gone.
std::string str (const String& s) { return s.toStdString(); }
}

TEST ("xml: numbers are written as JUCE writes them (serialiseDouble)")
{
    CHECK_EQ (str (text::serialiseDouble (0.5)), std::string ("0.5"));
    CHECK_EQ (str (text::serialiseDouble (1.0)), std::string ("1.0"));
    CHECK_EQ (str (text::serialiseDouble (-2.0)), std::string ("-2.0"));
    CHECK_EQ (str (text::serialiseDouble (0.1)), std::string ("0.1"));
    CHECK_EQ (str (text::serialiseDouble (100.25)), std::string ("100.25"));
    CHECK_EQ (str (text::serialiseDouble (1.0 / 3.0)), std::string ("0.3333333333333333"));
    CHECK_EQ (str (text::serialiseDouble (1.0e-6)), std::string ("1.0e-6"));
    CHECK_EQ (str (text::serialiseDouble (1234567.0)), std::string ("1.234567e6"));
    CHECK_EQ (str (text::serialiseDouble (0.0)), std::string ("0.0"));
    CHECK_EQ (str (text::serialiseDouble (0.123456, 3)), std::string ("0.123"));
}

TEST ("xml: an element is written as JUCE writes it, header, indents and all")
{
    XmlElement root ("SETTINGS");
    root.setAttribute ("name", "Kalibre & \"friends\" <3>");
    root.setAttribute ("gain", 0.5);
    root.setAttribute ("count", 3);
    auto* child = root.createNewChildElement ("TRACK");
    child->setAttribute ("title", String ("Caf\xc3\xa9\ttab\nline"));
    root.createNewChildElement ("EMPTY");
    auto* note = root.createNewChildElement ("NOTE");
    note->addTextElement ("Hello <world>\r\nagain");

    const std::string expected =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n\r\n"
        "<SETTINGS name=\"Kalibre &amp; &quot;friends&quot; &lt;3&gt;\" gain=\"0.5\"\r\n"   // 61 characters: wrapped
        "          count=\"3\">\r\n"
        "  <TRACK title=\"Caf&#233;&#9;tab&#10;line\"/>\r\n"
        "  <EMPTY/>\r\n"
        "  <NOTE>Hello &lt;world&gt;\r\nagain</NOTE>\r\n"
        "</SETTINGS>\r\n";
    CHECK_EQ (str (root.toString()), expected);
    CHECK_EQ (str (root.toString (XmlElement::TextFormat().singleLine().withoutHeader())),
              std::string ("<SETTINGS name=\"Kalibre &amp; &quot;friends&quot; &lt;3&gt;\" gain=\"0.5\" count=\"3\">"
                           "<TRACK title=\"Caf&#233;&#9;tab&#10;line\"/><EMPTY/><NOTE>Hello &lt;world&gt;\r\nagain</NOTE></SETTINGS>"));
}

TEST ("xml: attributes past 60 characters go onto a new line, lined up after the tag")
{
    XmlElement e ("PLUGIN");
    e.setAttribute ("name", "A rather long plug-in name");
    e.setAttribute ("format", "VST3");
    e.setAttribute ("manufacturer", "Somebody");
    e.setAttribute ("file", "/Library/Audio/Plug-Ins/VST3/Thing.vst3");
    const auto s = e.toString (XmlElement::TextFormat().withoutHeader()).toStdString();
    // name (34) + format (14) = 48, then manufacturer (25) makes 73: past 60, so file wraps.
    CHECK_EQ (s, std::string ("<PLUGIN name=\"A rather long plug-in name\" format=\"VST3\" manufacturer=\"Somebody\"\r\n"
                              "        file=\"/Library/Audio/Plug-Ins/VST3/Thing.vst3\"/>\r\n"));
}

TEST ("xml: read as JUCE reads: comments, CDATA, entities, line ends, names' case")
{
    const String text ("\xef\xbb\xbf<?xml version=\"1.0\"?>\n<!-- a comment -->\n<!DOCTYPE thing [<!ELEMENT x ANY>]>\n"
                       "<Root a='1' b=\"t&amp;x&#233;&#x1F600;\">\r\n"
                       "  <child n=\"2.5\"/>\r\n"
                       "  <!-- skipped -->\r\n"
                       "  <text>one\r\ntwo &lt; &unknown; <![CDATA[<raw>]]></text>\r\n"
                       "</whatever>");
    auto root = parseXML (String (text.toStdString().substr (3)));
    CHECK (root != nullptr);
    if (root == nullptr) return;
    CHECK_EQ (str (root->getTagName()), std::string ("Root"));
    CHECK_EQ (root->getIntAttribute ("a"), 1);
    CHECK_EQ (str (root->getStringAttribute ("b")), std::string ("t&x\xc3\xa9\xf0\x9f\x98\x80"));
    CHECK (! root->hasAttribute ("A"));   // attributes' names: exactly
    CHECK_EQ (root->getNumChildElements(), 2);   // spaces alone aren't text
    auto* child = root->getChildByName ("CHILD");   // tags: ignoring case
    CHECK (child != nullptr);
    if (child != nullptr) CHECK_EQ (child->getDoubleAttribute ("n"), 2.5);
    auto* t = root->getChildByName ("text");
    CHECK (t != nullptr);
    if (t != nullptr)
    {
        CHECK_EQ (t->getNumChildElements(), 2);   // the text, then the CDATA
        CHECK_EQ (str (t->getAllSubText()), std::string ("one\ntwo < unknown <raw>"));
    }
    CHECK (parseXML (String ("not xml")) == nullptr);
    CHECK (parseXML (String ("<a><b></a>")) == nullptr);   // b never closed: a's close is b's, then a's is missing
    CHECK (parseXML (String ("")) == nullptr);
}

TEST ("xml: what's written reads back the same")
{
    XmlElement root ("A");
    root.setAttribute ("x", "\xe2\x99\xab notes\r\n");
    root.setAttribute ("y", 1.0e-7);
    auto* b = root.createNewChildElement ("B");
    b->addTextElement ("text & more");
    b->createNewChildElement ("C")->setAttribute ("z", -42);
    auto back = parseXML (root.toString());
    CHECK (back != nullptr);
    if (back != nullptr) CHECK (back->isEquivalentTo (&root, false));
}

TEST ("xml: a device's state in JUCE's binary wrapper")
{
    XmlElement e ("STATE");
    e.setAttribute ("v", 2);
    const auto bytes = xml::toBinary (e);
    const std::string text = "<?xml version=\"1.0\" encoding=\"UTF-8\"?> <STATE v=\"2\"/>";
    CHECK_EQ (bytes.size(), 8 + text.size() + 1);
    CHECK_EQ (bytes.substr (0, 4), std::string ("\x56\x43\x32\x21", 4));
    CHECK_EQ ((int) (unsigned char) bytes[4], (int) text.size());
    CHECK_EQ (bytes.substr (8, text.size()), text);
    CHECK_EQ ((int) bytes.back(), 0);
    auto back = xml::fromBinary (bytes.data(), bytes.size());
    CHECK (back != nullptr && back->isEquivalentTo (&e, false));
    CHECK (xml::fromBinary ("junkjunkjunk", 12) == nullptr);
}

TEST ("tree: a ValueTree's bytes are JUCE's")
{
    ValueTree t ("a");
    t.setProperty ("x", 1, nullptr);
    CHECK_EQ (t.toBytes(), std::string ("a\0\x01\x01x\0\x01\x05\x01\x01\0\0\0\0", 14));

    ValueTree root ("KalibreTool");
    root.setProperty ("tool", "lfo", nullptr).setProperty ("w", 400, nullptr).setProperty ("ratio", 0.25, nullptr)
        .setProperty ("on", true, nullptr).setProperty ("big", (int64_t) 1 << 40, nullptr);
    ValueTree item ("item");
    item.setProperty ("key", "k", nullptr);
    root.addChild (item, -1, nullptr);
    const auto bytes = root.toBytes();
    const auto back = ValueTree::readFromData (bytes.data(), bytes.size());
    CHECK (back.isEquivalentTo (root));
    CHECK_EQ (back.toBytes(), bytes);
    CHECK_EQ ((int) back.getProperty ("w"), 400);
    CHECK_EQ ((double) back.getProperty ("ratio"), 0.25);
    CHECK_EQ (str (back.getProperty ("ratio").toString()), std::string ("0.25"));
    CHECK_EQ (str (back.getProperty ("on").toString()), std::string ("1"));
    CHECK_EQ ((int) back.getProperty ("missing", 7), 7);
    CHECK_EQ (str (back.getChildWithName ("item").getProperty ("key").toString()), std::string ("k"));
    CHECK (! ValueTree::readFromData ("", 0).isValid());
    CHECK (! back.getChildWithName ("nothing").isValid());
}

TEST ("json: written as JUCE writes it, on many lines and on one")
{
    json::Value v = json::Value::object();
    v["name"] = "Song \"one\"\n\x01";
    v["tempo"] = 120.5;
    v["bars"] = 32;
    v["whole"] = 2.0;
    v["on"] = true;
    v["none"] = nullptr;
    v["list"] = json::Value::array ({ 1, "two", json::Value::array(), json::Value::object() });
    CHECK_EQ (str (json::toString (v)),
              std::string ("{\r\n"
                           "  \"name\": \"Song \\\"one\\\"\\n\\u0001\",\r\n"
                           "  \"tempo\": 120.5,\r\n"
                           "  \"bars\": 32,\r\n"
                           "  \"whole\": 2.0,\r\n"
                           "  \"on\": true,\r\n"
                           "  \"none\": null,\r\n"
                           "  \"list\": [\r\n"
                           "    1,\r\n"
                           "    \"two\",\r\n"
                           "    [],\r\n"
                           "    {\r\n"
                           "    }\r\n"
                           "  ]\r\n"
                           "}"));
    CHECK_EQ (str (json::toString (v["list"], true)), std::string ("[1, \"two\", [], {}]"));
    json::Format none;
    none.spacing = json::Spacing::none;
    CHECK_EQ (str (json::toString (v["list"], none)), std::string ("[1,\"two\",[],{}]"));
}

TEST ("json: read with JUCE's rules")
{
    auto v = json::parse (String ("{ \"a\": 1, 'skip': 2, \"b\": [1.5, -3, 'x\\u00e9\\ud83d\\ude00'], \"a\": 9, \"big\": 3000000000 }"));
    CHECK (v.is_null());   // a property's name must be in double quotes
    v = json::parse (String ("{ \"a\": 1, \"b\": [1.5, -3, 'x\\u00e9\\ud83d\\ude00'], \"a\": 9, \"big\": 3000000000 } trailing"));
    CHECK (v.is_object());
    CHECK_EQ (v.begin().key(), std::string ("a"));   // first place, last value
    CHECK_EQ (v["a"].get<int>(), 9);
    CHECK_EQ (v["b"][0].get<double>(), 1.5);
    CHECK_EQ (v["b"][1].get<int>(), -3);
    CHECK_EQ (v["b"][2].get<std::string>(), std::string ("x\xc3\xa9\xf0\x9f\x98\x80"));
    CHECK_EQ (v["big"].get<int64_t>(), (int64_t) 3000000000LL);
    CHECK (json::parse (String ("\"just a string\"")).is_null());   // must start with { or [
    CHECK_EQ (json::fromString (String ("\"just a string\"")).get<std::string>(), std::string ("just a string"));
    json::Value r;
    String error;
    CHECK (! json::parse (String ("{\n  \"a\" 1 }"), r, &error));
    CHECK_EQ (str (error), std::string ("2:7: error: Expected ':'"));
    const auto text = json::toString (v);
    CHECK_EQ (str (json::toString (json::parse (text))), str (text));
}

TEST ("tree: a property set again to what counts as the same is left as it was, as JUCE's (-0.0 stays)")
{
    ValueTree t ("a");
    t.setProperty ("x", -0.0, nullptr);
    t.setProperty ("x", 0.0, nullptr);
    CHECK (std::signbit ((double) t.getProperty ("x")));
    t.setProperty ("x", 1, nullptr);   // another kind: replaced
    CHECK (t.getProperty ("x").isInt());
    CHECK (var (1).equals (var (1.0)) && var (1).equals (var (String ("1"))) && ! var (1).equalsWithSameType (var (1.0)));
}
