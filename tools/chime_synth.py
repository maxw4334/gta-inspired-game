import wave,struct,math,sys
R=48000; n=int(R*0.75); o=[]
for i in range(n):
    t=i/R; v=0
    for t0,f,a in((0,880,.42),(.13,1318.5,.5)):
        u=t-t0
        if u>0:
            e=min(1,u/.004)*math.exp(-u*7.5)
            v+=a*e*(math.sin(2*math.pi*f*u)+.22*math.exp(-u*10)*math.sin(2*math.pi*f*2.76*u)+.1*math.sin(2*math.pi*f*2*u))
    o.append(max(-1,min(1,v*.7*min(1,(n-i)/2000))))
w=wave.open(sys.argv[1],'wb'); w.setparams((1,2,R,n,'NONE','')); w.writeframes(b''.join(struct.pack('<h',int(x*32000)) for x in o)); w.close()
