// Kalibre Test Plugin's LV2 bundle files (Lv2.cpp), as JUCE's plug-in maker
// writes them for it (its juce_audio_plugin_client_LV2.cpp's RecallFeature):
// written by the plug-in when a host (or the build, Lv2Recall.cpp) asks
// through JUCE's turtle_recall extension. The window's kind and its idle
// interface are each system's, as JUCE's.
#pragma once

#if defined (__APPLE__)
 #define KT_LV2_UI_KIND "CocoaUI"
 #define KT_LV2_UI_IDLE ""
#else
 #define KT_LV2_UI_KIND "X11UI"
 #define KT_LV2_UI_IDLE "\t\tui:idleInterface ,\n"
#endif

namespace kaltest::lv2ttl
{
inline const char* const manifest =
    R"ttl(@prefix lv2:   <http://lv2plug.in/ns/lv2core#> .
@prefix rdfs:  <http://www.w3.org/2000/01/rdf-schema#> .
@prefix pset:  <http://lv2plug.in/ns/ext/presets#> .
@prefix state: <http://lv2plug.in/ns/ext/state#> .
@prefix ui:    <http://lv2plug.in/ns/extensions/ui#> .
@prefix xsd:   <http://www.w3.org/2001/XMLSchema#> .

<urn:kalibre:testplugin>
	a lv2:Plugin ;
	lv2:binary <libKalibre%20Test%20Plugin.so> ;
	rdfs:seeAlso <dsp.ttl> .

<urn:kalibre:testplugin:UI>
	a ui:)ttl"
    KT_LV2_UI_KIND
    R"ttl( ;
	lv2:binary <libKalibre%20Test%20Plugin.so> ;
	rdfs:seeAlso <ui.ttl> .

<urn:kalibre:testplugin:preset1>
	a pset:Preset ;
	lv2:appliesTo <urn:kalibre:testplugin> ;
	rdfs:label "Plain" ;
	state:state [ <urn:kalibre:testplugin:Program> "0"^^xsd:int ; ] .

<urn:kalibre:testplugin:preset2>
	a pset:Preset ;
	lv2:appliesTo <urn:kalibre:testplugin> ;
	rdfs:label "Quiet" ;
	state:state [ <urn:kalibre:testplugin:Program> "1"^^xsd:int ; ] .

<urn:kalibre:testplugin:preset3>
	a pset:Preset ;
	lv2:appliesTo <urn:kalibre:testplugin> ;
	rdfs:label "Loud" ;
	state:state [ <urn:kalibre:testplugin:Program> "2"^^xsd:int ; ] .

)ttl";

inline const char* const dsp =
    R"ttl(@prefix atom:  <http://lv2plug.in/ns/ext/atom#> .
@prefix bufs:  <http://lv2plug.in/ns/ext/buf-size#> .
@prefix doap:  <http://usefulinc.com/ns/doap#> .
@prefix foaf:  <http://xmlns.com/foaf/0.1/> .
@prefix lv2:   <http://lv2plug.in/ns/lv2core#> .
@prefix midi:  <http://lv2plug.in/ns/ext/midi#> .
@prefix opts:  <http://lv2plug.in/ns/ext/options#> .
@prefix param: <http://lv2plug.in/ns/ext/parameters#> .
@prefix patch: <http://lv2plug.in/ns/ext/patch#> .
@prefix pg:    <http://lv2plug.in/ns/ext/port-groups#> .
@prefix plug:  <urn:kalibre:testplugin:> .
@prefix pprop: <http://lv2plug.in/ns/ext/port-props#> .
@prefix rdfs:  <http://www.w3.org/2000/01/rdf-schema#> .
@prefix rdf:   <http://www.w3.org/1999/02/22-rdf-syntax-ns#> .
@prefix rsz:   <http://lv2plug.in/ns/ext/resize-port#> .
@prefix state: <http://lv2plug.in/ns/ext/state#> .
@prefix time:  <http://lv2plug.in/ns/ext/time#> .
@prefix ui:    <http://lv2plug.in/ns/extensions/ui#> .
@prefix units: <http://lv2plug.in/ns/extensions/units#> .
@prefix urid:  <http://lv2plug.in/ns/ext/urid#> .
@prefix xsd:   <http://www.w3.org/2001/XMLSchema#> .

plug:gain
	a lv2:Parameter ;
	rdfs:label "Gain" ;
	rdfs:range atom:Float ;
	lv2:default 1 ;
	lv2:minimum 0 ;
	lv2:maximum 2 .

plug:mode
	a lv2:Parameter ;
	rdfs:label "Mode" ;
	rdfs:range atom:Float ;
	lv2:default 0 ;
	lv2:minimum 0 ;
	lv2:maximum 2	 ;
	lv2:portProperty lv2:enumeration ;
	lv2:scalePoint [
		rdfs:label "Through" ;
		rdf:value 0 ;
	], [
		rdfs:label "Square" ;
		rdf:value 1 ;
	], [
		rdfs:label "Half" ;
		rdf:value 2 ;
	] .

plug:invert
	a lv2:Parameter ;
	rdfs:label "Invert" ;
	rdfs:range atom:Float ;
	lv2:default 0 ;
	lv2:minimum 0 ;
	lv2:maximum 1	 ;
	lv2:portProperty lv2:enumeration , lv2:toggled ;
	lv2:scalePoint [
		rdfs:label "Off" ;
		rdf:value 0 ;
	], [
		rdfs:label "On" ;
		rdf:value 1 ;
	] .

plug:latency
	a lv2:Parameter ;
	rdfs:label "Latency" ;
	rdfs:range atom:Float ;
	lv2:default 0 ;
	lv2:minimum 0 ;
	lv2:maximum 2	 ;
	lv2:portProperty lv2:enumeration ;
	lv2:scalePoint [
		rdfs:label "0" ;
		rdf:value 0 ;
	], [
		rdfs:label "100" ;
		rdf:value 1 ;
	], [
		rdfs:label "300" ;
		rdf:value 2 ;
	] .

plug:brightness
	a lv2:Parameter ;
	rdfs:label "Brightness" ;
	pg:group plug:paramgroup_tone ;
	rdfs:range atom:Float ;
	lv2:default 0.5 ;
	lv2:minimum 0 ;
	lv2:maximum 1 .

plug:width
	a lv2:Parameter ;
	rdfs:label "Width" ;
	pg:group plug:paramgroup_tone ;
	rdfs:range atom:Float ;
	lv2:default 0.25 ;
	lv2:minimum 0 ;
	lv2:maximum 1 .

plug:paramgroup_tone
	a pg:Group ;
	lv2:symbol "paramgroup_tone" ;
	lv2:name "Tone" .

plug:input_group_1
	a pg:InputGroup ;
	lv2:name "Input" ;
	lv2:symbol "input_group_1" .

plug:input_group_2
	a pg:InputGroup ;
	lv2:name "Sidechain" ;
	lv2:symbol "input_group_2" .

plug:output_group_1
	a pg:OutputGroup ;
	lv2:name "Output" ;
	lv2:symbol "output_group_1" .

plug:output_group_2
	a pg:OutputGroup ;
	lv2:name "Second" ;
	lv2:symbol "output_group_2" .

<urn:kalibre:testplugin>
	ui:ui <urn:kalibre:testplugin:UI> ;
	a lv2:Plugin ;
	doap:name "Kalibre Test Plugin" ;
	doap:description "Kalibre Test Plugin" ;
	lv2:minorVersion 0 ;
	lv2:microVersion 0 ;
	doap:maintainer [
		a foaf:Person ;
		foaf:name "Kalibre" ;
		foaf:homepage <> ;
		foaf:mbox <> ;
	] ;
	doap:release [
		a doap:Version ;
		doap:revision ")ttl" KT_VERSION R"ttl(" ;
	] ;
	lv2:optionalFeature
		lv2:hardRTCapable ;
	lv2:extensionData
		state:interface ;
	lv2:requiredFeature
		urid:map ,
		opts:options ,
		bufs:boundedBlockLength ;
	pg:mainInput plug:input_group_1 ;
	pg:mainOutput plug:output_group_1 ;
	patch:writable
		plug:gain ,
		plug:mode ,
		plug:invert ,
		plug:latency ,
		plug:brightness ,
		plug:width ;
	patch:readable
		plug:gain ,
		plug:mode ,
		plug:invert ,
		plug:latency ,
		plug:brightness ,
		plug:width ;
	lv2:port [
		a lv2:InputPort , lv2:AudioPort ;
		lv2:index 0 ;
		lv2:symbol "audio_in_1" ;
		lv2:name "Audio In 1" ;
		pg:group plug:input_group_1 ;
		lv2:designation <http://lv2plug.in/ns/ext/port-groups#left> ;
	] , [
		a lv2:InputPort , lv2:AudioPort ;
		lv2:index 1 ;
		lv2:symbol "audio_in_2" ;
		lv2:name "Audio In 2" ;
		pg:group plug:input_group_1 ;
		lv2:designation <http://lv2plug.in/ns/ext/port-groups#right> ;
	] , [
		a lv2:InputPort , lv2:AudioPort ;
		lv2:index 2 ;
		lv2:symbol "audio_in_3" ;
		lv2:name "Audio In 3" ;
		pg:group plug:input_group_2 ;
		lv2:portProperty lv2:connectionOptional ;
		lv2:designation <http://lv2plug.in/ns/ext/port-groups#left> ;
	] , [
		a lv2:InputPort , lv2:AudioPort ;
		lv2:index 3 ;
		lv2:symbol "audio_in_4" ;
		lv2:name "Audio In 4" ;
		pg:group plug:input_group_2 ;
		lv2:portProperty lv2:connectionOptional ;
		lv2:designation <http://lv2plug.in/ns/ext/port-groups#right> ;
	] , [
		a lv2:OutputPort , lv2:AudioPort ;
		lv2:index 4 ;
		lv2:symbol "audio_out_1" ;
		lv2:name "Audio Out 1" ;
		pg:group plug:output_group_1 ;
		lv2:designation <http://lv2plug.in/ns/ext/port-groups#left> ;
	] , [
		a lv2:OutputPort , lv2:AudioPort ;
		lv2:index 5 ;
		lv2:symbol "audio_out_2" ;
		lv2:name "Audio Out 2" ;
		pg:group plug:output_group_1 ;
		lv2:designation <http://lv2plug.in/ns/ext/port-groups#right> ;
	] , [
		a lv2:OutputPort , lv2:AudioPort ;
		lv2:index 6 ;
		lv2:symbol "audio_out_3" ;
		lv2:name "Audio Out 3" ;
		pg:group plug:output_group_2 ;
		lv2:portProperty lv2:connectionOptional ;
		lv2:designation <http://lv2plug.in/ns/ext/port-groups#left> ;
	] , [
		a lv2:OutputPort , lv2:AudioPort ;
		lv2:index 7 ;
		lv2:symbol "audio_out_4" ;
		lv2:name "Audio Out 4" ;
		pg:group plug:output_group_2 ;
		lv2:portProperty lv2:connectionOptional ;
		lv2:designation <http://lv2plug.in/ns/ext/port-groups#right> ;
	] , [
		a lv2:InputPort , atom:AtomPort ;
		rsz:minimumSize 8624 ;
		atom:bufferType atom:Sequence ;
		atom:supports
			midi:MidiEvent ,
			patch:Message ,
			time:Position ;
		lv2:designation lv2:control ;
		lv2:index 8 ;
		lv2:symbol "in" ;
		lv2:name "In" ;
	] , [
		a lv2:OutputPort , atom:AtomPort ;
		rsz:minimumSize 8624 ;
		atom:bufferType atom:Sequence ;
		atom:supports
			midi:MidiEvent ,
			patch:Message ;
		lv2:designation lv2:control ;
		lv2:index 9 ;
		lv2:symbol "out" ;
		lv2:name "Out" ;
	] , [
		a lv2:OutputPort , lv2:ControlPort ;
		lv2:designation lv2:latency ;
		lv2:symbol "latency" ;
		lv2:name "Latency" ;
		lv2:index 10 ;
		lv2:portProperty lv2:reportsLatency , lv2:integer , lv2:connectionOptional , pprop:notOnGUI ;
		units:unit units:frame ;
	] , [
		a lv2:InputPort , lv2:ControlPort ;
		lv2:designation lv2:freeWheeling ;
		lv2:symbol "freeWheeling" ;
		lv2:name "Free Wheeling" ;
		lv2:default 0.0 ;
		lv2:minimum 0.0 ;
		lv2:maximum 1.0 ;
		lv2:index 11 ;
		lv2:portProperty lv2:toggled , lv2:connectionOptional , pprop:notOnGUI ;
	] , [
		a lv2:InputPort , lv2:ControlPort ;
		lv2:designation lv2:enabled ;
		lv2:symbol "enabled" ;
		lv2:name "Enabled" ;
		lv2:default 1.0 ;
		lv2:minimum 0.0 ;
		lv2:maximum 1.0 ;
		lv2:index 12 ;
		lv2:portProperty lv2:toggled , lv2:connectionOptional , pprop:notOnGUI ;
	] ;
	opts:supportedOption
		bufs:maxBlockLength .
)ttl";

inline const char* const ui =
    R"ttl(@prefix lv2:  <http://lv2plug.in/ns/lv2core#> .
@prefix opts: <http://lv2plug.in/ns/ext/options#> .
@prefix param: <http://lv2plug.in/ns/ext/parameters#> .
@prefix ui:   <http://lv2plug.in/ns/extensions/ui#> .
@prefix urid: <http://lv2plug.in/ns/ext/urid#> .

<urn:kalibre:testplugin:UI>
	lv2:extensionData
)ttl"
    KT_LV2_UI_IDLE
    R"ttl(		opts:interface ,
		ui:resize ;

	lv2:requiredFeature
)ttl"
    KT_LV2_UI_IDLE
    R"ttl(		urid:map ,
		ui:parent ,
		<http://lv2plug.in/ns/ext/instance-access> ;

	lv2:optionalFeature
		ui:resize ,
		opts:interface ,
		opts:options ;

	opts:supportedOption
		ui:scaleFactor ,
		param:sampleRate .
)ttl";

} // namespace kaltest::lv2ttl
