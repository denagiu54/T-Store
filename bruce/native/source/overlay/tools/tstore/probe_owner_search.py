"""Read-only public search API probe for user and organization owner queries."""
import json, urllib.request
from urllib.parse import urlencode
for owner in ('denagiu54','BruceDevices'):
    url='https://api.github.com/search/repositories?'+urlencode(dict(q='user:'+owner+' fork:true',per_page=5,page=1))
    request=urllib.request.Request(url,headers={'User-Agent':'T-Store-Bruce/1','Accept':'application/vnd.github+json'})
    with urllib.request.urlopen(request,timeout=20) as response:
        result=json.load(response)
        assert result['total_count']>0
        assert all(item['owner']['login'].lower()==owner.lower() for item in result['items'])
        print(owner,response.status,result['total_count'],'repositories; owner match verified')
