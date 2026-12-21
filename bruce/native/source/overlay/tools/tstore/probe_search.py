"""Read-only probe for the exact public search request reported on the device."""
import json
import urllib.request
import urllib.error
url='https://api.github.com/search/repositories?q=t-store&per_page=5&page=1'
request=urllib.request.Request(url,headers={'User-Agent':'T-Store-Bruce/1','Accept':'application/vnd.github+json','Accept-Encoding':'identity'})
try:
    response=urllib.request.urlopen(request,timeout=20)
except urllib.error.HTTPError as error:
    response=error
with response:
    body=response.read(2*1024*1024+1)
    info={'status':response.status,'bytes':len(body),'headers':dict(response.headers)}
    if response.status==200:
        value=json.loads(body)
        info['repositories']=[item['full_name'] for item in value.get('items',[])]
    else:
        try:info['message']=json.loads(body).get('message')
        except Exception:info['message']='Non-JSON error body'
    print(json.dumps(info,indent=2))
