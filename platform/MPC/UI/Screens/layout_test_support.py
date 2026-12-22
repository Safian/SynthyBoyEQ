def fragment(w,h):
    return {"componentsData":[{"bounds":{"boundsType":"Absolute","bounds":f"0 0 {w} {h}"}}]}

def sample_fragments():
    result = {k:fragment(160,60) for k in ("selector","action","toggle")}
    result.update({k:fragment(160,136) for k in ("dial","bipolar")})
    return result

def assert_layout(test, page):
    test.assertTrue(page["controls"])
    test.assertTrue(all(c["hostHandle"] is None for c in page["controls"]))
    rects = [page["plot"]["rect"]]+[c["rect"] for c in page["controls"]]
    width,height=page["canvas"]
    for i,(x,y,w,h) in enumerate(rects):
        test.assertGreaterEqual(min(x,y),0)
        test.assertGreater(min(w,h),0)
        test.assertLessEqual(x+w,width)
        test.assertLessEqual(y+h,height)
        for a,b,c,d in rects[:i]:
            test.assertTrue(x+w<=a or a+c<=x or y+h<=b or b+d<=y)
