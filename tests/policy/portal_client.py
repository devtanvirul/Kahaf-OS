"""Exercise the lab customer endpoint from isolated network peers."""
import http.client
import re
import sys
import time

origin="http://192.0.2.1:8080"


def request(path="/",status=200,form=None,headers=None):
    params={"Origin":origin,"Content-Type":"application/x-www-form-urlencoded"}
    params.update(headers or {})
    conn=http.client.HTTPConnection("192.0.2.1",8080,timeout=3)
    try:
        conn.request("GET" if form is None else "POST",path,body=form,headers=params)
        response=conn.getresponse()
        data=response.read().decode()
        assert response.status==status, (path,response.status,status)
        assert response.getheader("Cache-Control")=="no-store"
        if status==303:
            assert response.getheader("Location")=="/"
        if status!=200:
            assert not data
        return data
    finally:
        conn.close()


mode=sys.argv[1]
if mode=="refused":
    try:
        request()
    except ConnectionRefusedError:
        pass
    else:
        raise AssertionError("portal reachable during suspension")
elif mode=="denied":
    try:
        request()
    except (ConnectionRefusedError,TimeoutError):
        pass
    else:
        raise AssertionError("noncustomer reached portal")
elif mode in ("grace","before-publish"):
    for _ in range(50):
        try:
            page=request()
            break
        except ConnectionRefusedError:
            time.sleep(.1)
    else:
        raise AssertionError("listener startup")
    assert "গ্রাহক এক" in page and "গ্রাহক দুই" not in page and "0123456789" not in page
    assert "পরীক্ষা নেট" in page and "বিল দিন &lt;এখানে&gt;" in page
    assert "tel:+8801700000000" in page and "{name}" not in page
    assert "form-action 'self'" in page
    proof=re.search('name="token" value="([0-9a-f]{32})"',page)[1]
    request("/api/login",404)
    request("/?owner=2",404)
    request(status=400,headers={"Host":"invalid"})
    form="token="+proof
    request("/ack",403,form,{"Origin":"http://example.invalid"})
    request("/ack",403,"token="+"0"*32)
    if mode=="before-publish":
        print(proof)
    else:
        request("/ack",303,form)
        request("/ack",403,form)
        assert "<form" not in request()
elif mode=="published":
    request("/ack",403,"token="+sys.argv[2])
    page=request()
    assert "লাইভ ল্যাব নেট" in page and "আপডেট বার্তা গ্রাহক এক" in page
    assert "0123456789" not in page and "গ্রাহক দুই" not in page
    proof=re.search('name="token" value="([0-9a-f]{32})"',page)[1]
    form="token="+proof
    request("/ack",303,form)
    request("/ack",403,form)
    assert "<form" not in request()
elif mode=="restarted":
    for _ in range(50):
        try:
            page=request()
            break
        except ConnectionRefusedError:
            time.sleep(.1)
    else:
        raise AssertionError("listener restart")
    assert "লাইভ ল্যাব নেট" in page and "<form" not in page
elif mode=="published-expired":
    page=request()
    assert "লাইভ ল্যাব নেট" in page and "নতুন মেয়াদ" in page and "{date}" not in page
    assert "গ্রাহক দুই" in page and "গ্রাহক এক" not in page and "0123456789" not in page
elif mode=="expired":
    data=request(headers={"X-Forwarded-For":"192.0.2.2"})
    assert "গ্রাহক দুই" in data and "গ্রাহক এক" not in data
    assert "পরীক্ষা নেট" in data and "tel:+8801700000000" in data and "0123456789" not in data
    assert "ইন্টারনেটের মেয়াদ শেষ" in data and "<form" not in data
elif mode=="free":
    request(status=204)
else:
    raise AssertionError("unknown mode")
