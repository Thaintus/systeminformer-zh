"""Read call argument expressions without evaluating or rewriting C/C++ source."""
from ui_strings import TOKEN


def calls(source,names):
    tokens=[t for t in TOKEN.finditer(source) if not t.group().isspace() and not t.group().startswith(('//','/*'))]
    for i,token in enumerate(tokens[:-1]):
        if token.group() not in names or tokens[i+1].group()!='(':
            continue
        start,depth=i+2,0
        args=[]
        for j in range(start,len(tokens)):
            value=tokens[j].group()
            if value in {',',')'} and depth==0:
                a=tokens[start].start() if j>start else tokens[j].start()
                b=tokens[j-1].end() if j>start else a
                args.append((a,b,source[a:b]))
                start=j+1
                if value==')':
                    yield token.group(),token.start(),args
                    break
            elif value in {'(','[','{'}:
                depth+=1
            elif value in {')',']','}'}:
                depth-=1
