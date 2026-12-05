#pragma once
// Sample Grabber und Null Renderer von DirectShow (qedit.dll), selbst deklariert.
//
// Das Windows SDK 7.1A enthält qedit.h nicht mehr (geprüft 05.12.2026: kein qedit.h unter
// "Microsoft SDKs/Windows/v7.1A/Include"). Die Kennungen und die Reihenfolge der Methoden stammen aus der
// öffentlichen Dokumentation von Microsoft (DirectShow-Referenz "ISampleGrabber", "ISampleGrabberCB",
// "Sample Grabber Filter", "Null Renderer Filter"; dort als Bestandteil von qedit.h des DirectX SDK
// beschrieben). Die CLSIDs sind auf dem Entwicklungsrechner (Windows 11) in HKCR\CLSID für qedit.dll
// eingetragen ("Sample Grabber", "Null Renderer"), die Schnittstellen sind am laufenden Graphen geprüft
// (tests/test_video.cpp). Nur nach <dshow.h> einbinden.
#include <dshow.h>

namespace sacred::dshow {

// {C1F400A0-3F08-11d3-9F0B-006008039E37}
const CLSID kClsidSampleGrabber = {0xC1F400A0, 0x3F08, 0x11d3, {0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37}};
// {C1F400A4-3F08-11d3-9F0B-006008039E37}
const CLSID kClsidNullRenderer = {0xC1F400A4, 0x3F08, 0x11d3, {0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37}};
// {6B652FFF-11FE-4fce-92AD-0266B5D7C78F}
const IID kIidSampleGrabber = {0x6B652FFF, 0x11FE, 0x4fce, {0x92, 0xAD, 0x02, 0x66, 0xB5, 0xD7, 0xC7, 0x8F}};
// {0579154A-2B53-4994-B0D0-E773148EFF85}
const IID kIidSampleGrabberCB = {0x0579154A, 0x2B53, 0x4994, {0xB0, 0xD0, 0xE7, 0x73, 0x14, 0x8E, 0xFF, 0x85}};

// Rückruf des Sample Grabbers. SetCallback(cb, 0) ruft SampleCB, (cb, 1) BufferCB, beide im Streaming-
// Faden des Graphen, bevor das Bild zum nachfolgenden Filter geht.
struct ISampleGrabberCB : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SampleCB(double sample_time, IMediaSample* sample) = 0;
    virtual HRESULT STDMETHODCALLTYPE BufferCB(double sample_time, BYTE* buffer, long length) = 0;
};

struct ISampleGrabber : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetOneShot(BOOL one_shot) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMediaType(const AM_MEDIA_TYPE* type) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetConnectedMediaType(AM_MEDIA_TYPE* type) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBufferSamples(BOOL buffer) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentBuffer(long* size, long* buffer) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSample(IMediaSample** sample) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCallback(ISampleGrabberCB* callback, long which_method) = 0;
};

}  // namespace sacred::dshow
