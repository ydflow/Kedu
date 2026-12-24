// Entirely synthetic local chat window for the Windows bridge integration test.
// Run with Electron and a scratch directory. No access to a real chat client.
const {app,BrowserWindow,session} = require('electron')
const path = require('path')
const fs = require('fs')
const scratch = path.resolve(process.argv[2])
const mode = process.argv[3] || 'regular'
fs.mkdirSync(scratch,{recursive:true})
app.setPath('userData',path.join(scratch,'test-profile'))
app.commandLine.appendSwitch('disable-background-networking')
app.commandLine.appendSwitch('disable-component-update')
app.commandLine.appendSwitch('disable-renderer-backgrounding')
app.commandLine.appendSwitch('disable-backgrounding-occluded-windows')
app.commandLine.appendSwitch('disable-background-timer-throttling')
app.disableHardwareAcceleration()
const title = 'Kedu sample 8C3B'
let win
async function run(){
  await app.whenReady()
  session.defaultSession.webRequest.onBeforeRequest((r,cb)=>cb({cancel:!r.url.startsWith("data:") && !r.url.startsWith('devtools:')}))
  if (!mode.includes('lazy')) app.setAccessibilitySupportEnabled(true)
  const n = mode.includes('empty') ? 0 : mode.includes('single') ? 1 : mode.includes('many') ? 165 : 14
  const ask = ['怎样设计一个极简的对话目录？','先看一下现有的交互','给我三种不同的布局方案','能不能让它不挡住正文？','这里的颜色再淡一点，尽量和窗口本身融在一起','确认一下 Windows 兼容性','长回答怎么快速跳到开头？','对比一下滚动前后的位置','再看一下键盘焦点和输入框','来一组很长的对话做测试','补上高分屏的测试','把预览里的数字对齐','最后检查一下','好，准备验收']
  let body = ''
  for(let i=0;i<n;i++){
    let q=ask[i%ask.length]
    if (mode.includes('repeat') && i>3) q='继续'
    body+='<section><div class="bubble rounded-xl bg-user-message whitespace-pre-wrap" data-user-message-bubble="true"><p>'+q+'</p></div><div class="answer"><h2>第 '+(i+1)+' 轮</h2>'+('<p>模拟对话，仅检查滚动、定位与显示。</p>'.repeat((i%5+1)*2))+'<pre>sample\n'.repeat(2)+'local only</pre></pre></div></section>'
  }
  if (mode.includes('single')) body=body.replace('</section>', '<p>长回答内容</p>'.repeat(90)+'</section>')
  if(!mode.includes('flat')) body=body.replaceAll('data-user-message-bubble="true"', 'data-user-message-bubble="true" role="group" tabindex="-1"')
  let html = '<!doctype html><html lang="zh"><meta charset="UTF-8"><title>'+title+'</title>'+
  '<style>*{box-sizing:border-box}body{background:white;color:#202322;font:16px/1.65 "Microsoft YaHei UI";margin:0}header{height:64px;padding:12px}aside{position:fixed;width:240px;inset:0 auto 0 0;overflow-y:auto}main{margin-left:240px}#chat{height:calc(100vh - 185px);overflow-y:auto;padding:22px 54px 90px}section{margin-bottom:38px}.bubble{margin-left:auto;width:fit-content;max-width:80%;padding:10px 20px;background:#eee;border-radius:18px}.bubble p{margin:0}pre{max-height:60px;overflow:auto}footer{height:120px}</style>'+
  '<body><aside class="sidebar overflow-y-auto">'+('<p>历史项目</p>'.repeat(99))+'</aside><main><header>独立测试</header>'+
  '<div id="chat" class="min-h-0 flex-1 '+(mode.includes('unknown') ? 'studio-notes' : 'thread-scroll-container')+' overflow-y-auto" tabindex="0">'+body+'</div><footer><textarea>保留草稿</textarea></footer></main></body></html>'
  win = new BrowserWindow({title, x:-8500,y:100,width:1160,height:838,show:false,frame:false,
    focusable:false, skipTaskbar:true,webPreferences:{contextIsolation:true,nodeIntegration:false,sandbox:true,backgroundThrottling:false}})
  await win.loadURL('data:text/html;charset=utf-8,'+encodeURIComponent(html))
  win.showInactive()
  if (mode.includes('zoom')){
    win.webContents.setZoomFactor(1.5)
    await new Promise(resolve=>setTimeout(resolve,220))
    const w=await win.webContents.executeJavaScript('innerWidth')
    if (w>=1100) throw new Error('Zoom was not applied')
  }
  await win.webContents.executeJavaScript("document.querySelector('#chat').scrollTop=844")
  const id=win.getNativeWindowHandle().readUInt32LE()
  fs.writeFileSync(path.join(scratch,'ready.txt'),String(id))
  let seq=0, busy=false
  setInterval(async()=>{
    if (busy || win.isDestroyed()) return
    busy=true
    try {
      const f=path.join(scratch,'cmd.txt')
      if (fs.existsSync(f)) {
        const token=fs.readFileSync(f,'utf8').trim()
        if (token==='quit') { app.quit();return }
        if (token==='grow' && seq===0) {
          await win.webContents.executeJavaScript("document.querySelector('#chat').insertAdjacentHTML('beforeend','<p>追加的回答</p>'.repeat(80))")
          seq=1
        }
        if (token==='switch' && seq<2) {
          await win.webContents.executeJavaScript("let list=document.querySelector('#chat'); let fresh=list.cloneNode(true);list.replaceWith(fresh);fresh.scrollTop=420;")
          seq=2
        }
      }
      const info=await win.webContents.executeJavaScript("(()=>{const chat=document.querySelector('#chat'),v=chat.getBoundingClientRect();return [chat.scrollTop,chat.scrollHeight,chat.clientHeight,document.querySelector('aside').scrollTop,document.querySelector('textarea').value==='保留草稿',...Array.from(document.querySelectorAll('.bubble'),e=>Math.round(e.getBoundingClientRect().top-v.top+chat.scrollTop))]})()")
      fs.writeFileSync(path.join(scratch,'state.txt'),info.join(' '))
    }catch{}
    busy=false
  },75)
  setTimeout(()=>app.quit(),4*60*1000)
}
run().catch(e=>{fs.writeFileSync(path.join(scratch,'error.txt'),String(e));app.exit(2)})
