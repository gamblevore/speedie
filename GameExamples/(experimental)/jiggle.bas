Attribute VB_Name = "Blob"
Option Explicit

' jiggly blobs. Play, then grab them with the mouse
' up arrow pumps up the last one you grabbed
' C = colours, space = restart, esc = stop

Private Type POINTAPI
    x As Long
    y As Long
End Type
Private Type MSG
    hwnd As LongPtr
    message As Long
    wParam As LongPtr
    lParam As LongPtr
    time As Long
    pt As POINTAPI
End Type

Private Declare PtrSafe Function GetAsyncKeyState Lib "user32" (ByVal vKey As Long) As Integer
Private Declare PtrSafe Function GetCursorPos Lib "user32" (p As POINTAPI) As Long
Private Declare PtrSafe Function GetForegroundWindow Lib "user32" () As LongPtr
Private Declare PtrSafe Function PeekMessage Lib "user32" Alias "PeekMessageA" (lpMsg As MSG, ByVal hwnd As LongPtr, ByVal wMsgFilterMin As Long, ByVal wMsgFilterMax As Long, ByVal wRemoveMsg As Long) As Long
Private Declare PtrSafe Function timeGetTime Lib "winmm.dll" () As Long
Private Declare PtrSafe Function timeBeginPeriod Lib "winmm.dll" (ByVal uPeriod As Long) As Long
Private Declare PtrSafe Function timeEndPeriod Lib "winmm.dll" (ByVal uPeriod As Long) As Long

Const DOTS = 32
Const COLS_ = 160
Const FLOOR_Y = 54
Const LAST_ROW = 64
Const R = 12 ' how big he is, in cells
Const TALL = 9, WIDE = 10 ' patch size. TALL has to go into 54
Const STEPS = 300
Const PI = 3.14159265

' no real formula behind these, just what looked right
Const BENDY = 830
Const SMOOTH = 27
Const PRESSURE = 380 ' how hard the air pushes
Const SHOVE = 5000
Const PULL = 5000 ' how hard the mouse pulls

' 1 is pink, 2 is blue
Dim x(1 To 2, 0 To DOTS - 1) As Double, y(1 To 2, 0 To DOTS - 1) As Double
Dim vx(1 To 2, 0 To DOTS - 1) As Double, vy(1 To 2, 0 To DOTS - 1) As Double
Dim fx(1 To 2, 0 To DOTS - 1) As Double, fy(1 To 2, 0 To DOTS - 1) As Double
Dim midX(1 To 2) As Double, midY(1 To 2) As Double
Dim air(1 To 2) As Double, alive(1 To 2) As Boolean
Dim homeX(0 To DOTS - 1) As Double, homeY(0 To DOTS - 1) As Double
Dim nextDot(0 To DOTS - 1) As Long, lastDot(0 To DOTS - 1) As Long
Dim normalSpace As Double

Dim springs As Double, startAir As Double, gravity As Double, wobbleLoss As Double, sticky As Double, skin As Double, blobs As Long

' the little ones after he bursts
Const BABIES = 16
Dim bx(1 To 2 * BABIES) As Double, by(1 To 2 * BABIES) As Double
Dim bvx(1 To 2 * BABIES) As Double, bvy(1 To 2 * BABIES) As Double
Dim bSize(1 To 2 * BABIES) As Double, born(1 To 2 * BABIES) As Boolean
Dim flat(1 To 2 * BABIES) As Double, flatSpeed(1 To 2 * BABIES) As Double

Dim holding As Boolean, heldBlob As Long, held As Long, mouseX As Double, mouseY As Double

Dim shown(1 To FLOOR_Y, 1 To COLS_) As Long
Dim sh As Worksheet, running As Boolean

Private Function SettingList() As Variant
    SettingList = Array( _
        Array("springs", 300, "How springy it is, in other words how hard it pulls back to its normal shape"), _
        Array("air", 1, "Self explanatory, how much air is in it"), _
        Array("gravity", 135, "You should know this one if you are older than 2"), _
        Array("wobble loss", 1.1, "How quickly it loses its jigglyness"), _
        Array("sticky", 5500, "How hard it grips the floor, e.g. 0 wouldn't stick at all and would bounce off"), _
        Array("skin", 2.9, "How strong the skin of the blob is"), _
        Array("number of blobs", 2, "1 or 2 (more than 2 would obliterate Excel)"))
End Function

' my channel watermark so ppl can't steal my vids,
' the watermark stays in the background
Private Sub DrawName()
    ColourIn 5, 10, 3, RGB(224, 224, 236), Array( _
        "#   #  ###  ##### #   # #   #  ###  #   #  ### ", _
        "## ## #   #   #   #   # ##  # #   # #   # #   #", _
        "# # # #   #   #   #   # ##  # #   # #   # #   #", _
        "# # # #####   #   ##### # # # #   # #   # #####", _
        "#   # #   #   #   #   # #  ## #   # #   # #   #", _
        "#   # #   #   #   #   # #  ## #   #  # #  #   #", _
        "#   # #   #   #   #   # #   #  ###    #   #   #")
    ColourIn 28, 54, 1, RGB(255, 176, 176), Array( _
        " ######## ", _
        "####  ####", _
        "####   ###", _
        "####    ##", _
        "####   ###", _
        "####  ####", _
        " ######## ")
    ColourIn 28, 67, 1, RGB(205, 205, 222), Array( _
        "#   #  ###  #   # ##### #   # ####  #####", _
        "#   # #   # #   #   #   #   # #   # #    ", _
        " # #  #   # #   #   #   #   # #   # #    ", _
        "  #   #   # #   #   #   #   # ####  #### ", _
        "  #   #   # #   #   #   #   # #   # #    ", _
        "  #   #   # #   #   #   #   # #   # #    ", _
        "  #    ###   ###    #    ###  ####  #####")
End Sub

' every # turns into a square, big cells wide
Private Sub ColourIn(top_ As Long, left_ As Long, big As Long, col As Long, pic As Variant)
    Dim rw As Long, c As Long
    For rw = 0 To UBound(pic)
        For c = 1 To Len(pic(rw))
            If Mid(pic(rw), c, 1) = "#" Then sh.Cells(top_ + rw * big, left_ + (c - 1) * big).Resize(big, big).Interior.Color = col
        Next c
    Next rw
End Sub

Sub ResetSettings()
    Dim s As Variant
    Set sh = ThisWorkbook.Worksheets("jiggly ah jelly sim")
    For Each s In SettingList()
        sh.Range(Replace(s(0), " ", "")).Value = s(1)
    Next s
    If running Then ReadSettings: Drop
End Sub

Sub Restart()
    If running Then Drop Else Play
End Sub

Private Sub ReadSettings()
    springs = Setting("springs", 300)
    startAir = Setting("air", 1): If startAir < 0.1 Then startAir = 0.1
    gravity = Setting("gravity", 135)
    wobbleLoss = Setting("wobbleloss", 1.1)
    sticky = Setting("sticky", 5500)
    skin = Setting("skin", 2.9): If skin < 1.2 Then skin = 1.2 ' any lower and he bursts when he lands
    blobs = IIf(Setting("numberofblobs", 2) >= 2, 2, 1)
End Sub

Private Function Setting(nm As String, normal As Double) As Double
    Setting = normal
    If Not IsEmpty(sh.Range(nm).Value) And IsNumeric(sh.Range(nm).Value) Then Setting = Abs(sh.Range(nm).Value)
End Function

Private Sub FitWindow()
    sh.Range(sh.Cells(1, 1), sh.Cells(LAST_ROW, COLS_)).Select
    ActiveWindow.Zoom = True
    ActiveWindow.ScrollRow = 1: ActiveWindow.ScrollColumn = 1
    sh.Cells(LAST_ROW, 1).Select
End Sub

Sub Play()
    Dim t0 As Long, now_ As Long, done As Long, n As Long, i As Long, frames As Long, fpsTime As Long
    Dim p As POINTAPI, under As Object, down As Boolean, wasDown As Boolean, pumping As Boolean
    Dim k As Long

    If running Then Exit Sub
    On Error GoTo oops
    Set sh = ThisWorkbook.Worksheets("jiggly ah jelly sim")
    sh.Activate
    ReadSettings
    Application.EnableCancelKey = xlDisabled
    timeBeginPeriod 1
    running = True
    FitWindow
    sh.Range(sh.Cells(1, 1), sh.Cells(FLOOR_Y, COLS_)).ClearContents
    Erase shown
    If sh.Cells(1, 1).FormatConditions.Count = 0 Then Colours
    Drop

    t0 = timeGetTime: fpsTime = t0
    Do
        EatInput
        DoEvents
        If GetForegroundWindow = Application.hwnd Then
            If GetAsyncKeyState(vbKeyEscape) <> 0 Then Exit Do
            If GetAsyncKeyState(vbKeySpace) < 0 Then Drop
            pumping = GetAsyncKeyState(vbKeyUp) < 0
            If GetAsyncKeyState(vbKeyC) And 1 Then Colours
            down = GetAsyncKeyState(vbKeyLButton) < 0
            GetCursorPos p
            Set under = ActiveWindow.RangeFromPoint(p.x, p.y)
            If TypeName(under) = "Range" Then
                mouseX = under.Column - 0.5: mouseY = under.Row - 0.5
                If down And Not wasDown Then Grab
            ElseIf down And Not wasDown And Not under Is Nothing Then
                If under.Name = "ResetSettings" Then ResetSettings
                If under.Name = "Restart" Then Drop
            End If
            If Not down Then holding = False
            wasDown = down
        End If

        now_ = timeGetTime - t0
        n = Int(now_ / 1000 * STEPS) - done
        If n < 5 Then n = 0 ' 60 frames a second is plenty
        done = done + n
        ' if it's too far behind just skip some, otherwise it never catches up
        If n > STEPS / 8 Then n = STEPS / 8

        If pumping And n > 0 Then
            k = heldBlob
            If Not alive(k) Then k = 3 - k ' he's gone, do the other one
            If alive(k) Then
                air(k) = air(k) * (1 + 0.8 * n / STEPS)
                sh.Range("air").Value = Round(air(k), 1)
            End If
        End If

        For i = 1 To n
            If alive(1) And alive(2) Then Touch
            For k = 1 To 2
                If alive(k) Then
                    OneStep k
                    If Stretch(k) > skin Then Pop k
                End If
            Next k
            If Not alive(1) Or (blobs = 2 And Not alive(2)) Then BabyStep
        Next i
        If n > 0 Then
            DrawBlobs
            frames = frames + 1
        End If
        If timeGetTime - fpsTime > 1000 Then
            Application.StatusBar = Round(frames * 1000 / (timeGetTime - fpsTime)) & " frames a second      mouse = grab      up = pump      C = colours      space = restart      esc = stop, then you can change the numbers"
            frames = 0: fpsTime = timeGetTime
        End If
    Loop

finished:
    On Error Resume Next
    holding = False
    running = False
    sh.Range("air").Value = startAir
    For i = 1 To 20: EatInput: DoEvents: Next i
    timeEndPeriod 1
    Application.EnableCancelKey = xlInterrupt
    Application.StatusBar = False
    Exit Sub
oops:
    Debug.Print Err.Description
    Resume finished
End Sub

' stops clicks getting to the sheet, otherwise grabbing him selects cells
Private Sub EatInput()
    Dim m As MSG
    Do While PeekMessage(m, 0, &H100, &H109, 1) <> 0: Loop
    Do While PeekMessage(m, 0, &H201, &H20E, 1) <> 0: Loop
End Sub

' 32 dots in a ring
Private Sub Drop()
    Dim i As Long, k As Long, a As Double, startX As Double
    For i = 0 To DOTS - 1
        a = 2 * PI * i / DOTS
        homeX(i) = R * Cos(a): homeY(i) = R * Sin(a)
        nextDot(i) = (i + 1) Mod DOTS: lastDot(i) = (i + DOTS - 1) Mod DOTS
    Next i
    For k = 1 To 2
        startX = 80
        If blobs = 2 Then startX = IIf(k = 1, 58, 102)
        For i = 0 To DOTS - 1
            x(k, i) = startX + homeX(i): y(k, i) = 14 + homeY(i)
            vx(k, i) = 0: vy(k, i) = 0: fx(k, i) = 0: fy(k, i) = 0
        Next i
        midX(k) = startX: midY(k) = 14
        air(k) = startAir
        alive(k) = k <= blobs
    Next k
    normalSpace = Space(1)
    Erase born
    holding = False: heldBlob = 1
    sh.Range("air").Value = startAir
End Sub

Private Sub Grab()
    Dim i As Long, k As Long, d As Double, best As Double
    best = 14
    For k = 1 To 2
        If alive(k) Then
            i = Nearest(k, mouseX, mouseY)
            d = Dist(x(k, i) - mouseX, y(k, i) - mouseY)
            If d < best Then best = d: held = i: heldBlob = k: holding = True
        End If
    Next k
End Sub

Private Function Dist(ByVal a As Double, ByVal b As Double) As Double
    Dist = Sqr(a * a + b * b)
End Function

' which dot is closest to this spot
Private Function Nearest(b As Long, ByVal px As Double, ByVal py As Double) As Long
    Dim i As Long, d As Double, best As Double
    best = 1E+30
    For i = 0 To DOTS - 1
        d = (x(b, i) - px) ^ 2 + (y(b, i) - py) ^ 2
        If d < best Then best = d: Nearest = i
    Next i
End Function

' how much room is inside him. add up a thin triangle from the middle to each bit of skin
Private Function Space(b As Long) As Double
    Dim i As Long, j As Long
    For i = 0 To DOTS - 1
        j = nextDot(i)
        Space = Space + ((x(b, i) - midX(b)) * (y(b, j) - midY(b)) _
            - (x(b, j) - midX(b)) * (y(b, i) - midY(b))) / 2
    Next i
End Function

' how stretched his skin is, 1 = normal
Private Function Stretch(b As Long) As Double
    Dim i As Long, total As Double
    For i = 0 To DOTS - 1
        total = total + Dist(x(b, nextDot(i)) - x(b, i), y(b, nextDot(i)) - y(b, i))
    Next i
    Stretch = total / (2 * PI * R)
End Function

' one tiny step. we do this 300 times a second
Private Sub OneStep(b As Long)
    Dim i As Long, j As Long, k As Long, d As Long
    Dim c As Double, s As Double, total As Double, push As Double, h As Double, room As Double
    Dim mvx As Double, mvy As Double, w As Double, grip As Double, slide As Double
    Dim dx(0 To DOTS - 1) As Double, dy(0 To DOTS - 1) As Double, ax(0 To DOTS - 1) As Double, ay(0 To DOTS - 1) As Double
    h = 1 / STEPS

    midX(b) = 0: midY(b) = 0
    For i = 0 To DOTS - 1
        midX(b) = midX(b) + x(b, i) / DOTS: midY(b) = midY(b) + y(b, i) / DOTS
        mvx = mvx + vx(b, i) / DOTS: mvy = mvy + vy(b, i) / DOTS
    Next i

    ' he can roll, so work out how far he's turned (c and s are the cos and sin of it)
    ' otherwise the springs twist him back round
    For i = 0 To DOTS - 1
        c = c + (x(b, i) - midX(b)) * homeX(i) + (y(b, i) - midY(b)) * homeY(i)
        s = s + (y(b, i) - midY(b)) * homeX(i) - (x(b, i) - midX(b)) * homeY(i)
    Next i
    total = Dist(c, s): If total = 0 Then total = 1
    c = c / total: s = s / total

    ' how far every dot is from where it needs to be
    For i = 0 To DOTS - 1
        dx(i) = midX(b) + homeX(i) * c - homeY(i) * s - x(b, i)
        dy(i) = midY(b) + homeX(i) * s + homeY(i) * c - y(b, i)
    Next i

    ' half the room = twice the push
    room = Space(b)
    If room < 10 Then room = 10 ' or the push goes crazy when he folds over
    push = PRESSURE * (air(b) * normalSpace / room - 1)

    For i = 0 To DOTS - 1
        j = nextDot(i): k = lastDot(i)
        ax(i) = springs * dx(i) + BENDY * (2 * dx(i) - dx(j) - dx(k))
        ay(i) = springs * dy(i) + BENDY * (2 * dy(i) - dy(j) - dy(k))
        ax(i) = ax(i) + push * (y(b, j) - y(b, k))
        ay(i) = ay(i) - push * (x(b, j) - x(b, k))
        ' slow the wobble but not the fall, and every dot drags the ones around it a bit
        ax(i) = ax(i) - wobbleLoss * (vx(b, i) - mvx) + SMOOTH * (vx(b, j) + vx(b, k) - 2 * vx(b, i))
        ay(i) = ay(i) - wobbleLoss * (vy(b, i) - mvy) + SMOOTH * (vy(b, j) + vy(b, k) - 2 * vy(b, i))
        ax(i) = ax(i) + fx(b, i)
        ay(i) = ay(i) + fy(b, i) + gravity
    Next i

    grip = sticky: slide = 1
    If holding And heldBlob = b Then
        ' the ones next to it come too, just one dot looks like a spike
        For d = -4 To 4
            i = (held + d + DOTS) Mod DOTS
            w = 1 - Abs(d) / 5
            ax(i) = ax(i) + w * (PULL * (mouseX - x(b, held)) - 70 * vx(b, i))
            ay(i) = ay(i) + w * (PULL * (mouseY - y(b, held)) - 70 * vy(b, i))
        Next d
        grip = sticky * 5: slide = 0.2
    End If

    For i = 0 To DOTS - 1
        ' real jelly is wet so it sticks
        If y(b, i) >= FLOOR_Y And ay(i) < 0 And ay(i) > -grip Then
            ay(i) = 0
            vx(b, i) = vx(b, i) * slide
        End If
        vx(b, i) = vx(b, i) + ax(i) * h: vy(b, i) = vy(b, i) + ay(i) * h
        x(b, i) = x(b, i) + vx(b, i) * h: y(b, i) = y(b, i) + vy(b, i) * h
        If y(b, i) > FLOOR_Y Then y(b, i) = FLOOR_Y: vy(b, i) = 0: vx(b, i) = vx(b, i) * 0.87
        If y(b, i) < 0 Then y(b, i) = 0: vy(b, i) = 0
        If x(b, i) < 1 Then x(b, i) = 1: vx(b, i) = 0
        If x(b, i) > COLS_ - 1 Then x(b, i) = COLS_ - 1: vx(b, i) = 0
    Next i
End Sub

' closer to the other one's middle than his skin is = inside him, so get out
Private Sub Touch()
    Dim a As Long, b As Long, i As Long, j As Long, d As Double, deep As Double, px As Double, py As Double, far(1 To 2) As Double
    For a = 1 To 2
        For i = 0 To DOTS - 1
            fx(a, i) = 0: fy(a, i) = 0
            d = Dist(x(a, i) - midX(a), y(a, i) - midY(a))
            If d > far(a) Then far(a) = d
        Next i
    Next a
    If Dist(midX(1) - midX(2), midY(1) - midY(2)) > far(1) + far(2) Then Exit Sub

    For a = 1 To 2
        b = 3 - a
        For i = 0 To DOTS - 1
            px = x(a, i) - midX(b): py = y(a, i) - midY(b)
            d = Dist(px, py)
            If d < far(b) And d > 0 Then
                ' closest dot is good enough, only gets it wrong on really deep dents
                j = Nearest(b, x(a, i), y(a, i))
                deep = Dist(x(b, j) - midX(b), y(b, j) - midY(b)) - d
                If deep > 0 Then
                    px = px / d * deep * SHOVE: py = py / d * deep * SHOVE
                    fx(a, i) = fx(a, i) + px: fy(a, i) = fy(a, i) + py
                    fx(b, j) = fx(b, j) - px: fy(b, j) = fy(b, j) - py
                End If
            End If
        Next i
    Next a
End Sub

Private Sub Pop(k As Long)
    Dim b As Long, i As Long, far As Double
    alive(k) = False
    If heldBlob = k Then holding = False
    ' only one left so Touch stops running, get rid of the last shove
    For i = 0 To DOTS - 1: fx(3 - k, i) = 0: fy(3 - k, i) = 0: Next i
    For b = 1 + BABIES * (k - 1) To BABIES * k
        born(b) = True
        bSize(b) = 2.6 + 2 * Rnd
        i = Int(Rnd * DOTS)
        far = 0.85 * Sqr(Rnd) ' without Sqr they bunch up in the middle
        bx(b) = midX(k) + (x(k, i) - midX(k)) * far
        by(b) = midY(k) + (y(k, i) - midY(k)) * far
        bvx(b) = (bx(b) - midX(k)) * 2.5
        bvy(b) = (by(b) - midY(k)) * 2.5 - 25
        flat(b) = 0: flatSpeed(b) = 20 * Rnd - 10
    Next b
End Sub

Private Sub BabyStep()
    Dim b As Long, o As Long, k As Long, i As Long, h As Double, dx As Double, dy As Double, d As Double, gap As Double
    h = 1 / STEPS
    For b = 1 To 2 * BABIES
        If born(b) Then
            bvy(b) = bvy(b) + gravity * h

            For o = b + 1 To 2 * BABIES
                If born(o) Then
                    dx = bx(b) - bx(o): dy = by(b) - by(o)
                    gap = bSize(b) + bSize(o)
                    If Abs(dx) < gap And Abs(dy) < gap Then
                        d = Dist(dx, dy)
                        If d < gap And d > 0 Then
                            dx = dx / d * (gap - d) * 400 * h: dy = dy / d * (gap - d) * 400 * h
                            bvx(b) = bvx(b) + dx: bvy(b) = bvy(b) + dy
                            bvx(o) = bvx(o) - dx: bvy(o) = bvy(o) - dy
                            ' hit from above = flat, from the side = tall
                            flatSpeed(b) = flatSpeed(b) + (Abs(dy) - Abs(dx)) * 0.12
                            flatSpeed(o) = flatSpeed(o) + (Abs(dy) - Abs(dx)) * 0.12
                        End If
                    End If
                End If
            Next o

            For k = 1 To 2
                If alive(k) Then
                    dx = bx(b) - midX(k): dy = by(b) - midY(k): d = Dist(dx, dy)
                    If d > 0 Then
                        i = Nearest(k, bx(b), by(b))
                        gap = bSize(b) + Dist(x(k, i) - midX(k), y(k, i) - midY(k)) - d
                        If gap > 0 Then
                            If gap > 4 Then gap = 4
                            dx = dx / d * gap * 400 * h: dy = dy / d * gap * 400 * h
                            bvx(b) = bvx(b) + dx: bvy(b) = bvy(b) + dy
                            vx(k, i) = vx(k, i) - dx: vy(k, i) = vy(k, i) - dy
                        End If
                    End If
                End If
            Next k

            flatSpeed(b) = flatSpeed(b) - (springs * 1.6 * flat(b) + 5 * flatSpeed(b)) * h
            flat(b) = flat(b) + flatSpeed(b) * h
            If flat(b) > 0.3 Then flat(b) = 0.3: flatSpeed(b) = 0
            If flat(b) < -0.2 Then flat(b) = -0.2: flatSpeed(b) = 0

            bvx(b) = bvx(b) * 0.998: bvy(b) = bvy(b) * 0.998
            bx(b) = bx(b) + bvx(b) * h: by(b) = by(b) + bvy(b) * h
            gap = by(b) + bSize(b) * (1 - flat(b)) - FLOOR_Y
            If gap > 0 Then
                by(b) = by(b) - gap
                If bvy(b) > 0 Then flatSpeed(b) = flatSpeed(b) + bvy(b) * 0.06: bvy(b) = -bvy(b) * 0.25
                bvx(b) = bvx(b) * 0.99
            End If
            If bx(b) < bSize(b) Then bx(b) = bSize(b): bvx(b) = Abs(bvx(b)) / 2
            If bx(b) > COLS_ - bSize(b) Then bx(b) = COLS_ - bSize(b): bvx(b) = -Abs(bvx(b)) / 2
        End If
    Next b
End Sub

' C key. underneath the colours it's just numbers
' (tried one extra rule that switches the others off, 60 frames a second went to 8)
Private Sub Colours()
    Dim area As Range
    Set area = sh.Range(sh.Cells(1, 1), sh.Cells(FLOOR_Y, COLS_))
    If area.FormatConditions.Count > 0 Then
        area.FormatConditions.Delete
        area.NumberFormat = "0"
    Else
        AddRule area, 1, RGB(255, 90, 150)
        AddRule area, 2, RGB(200, 20, 90)
        AddRule area, 3, RGB(255, 225, 235)
        AddRule area, 4, RGB(255, 130, 175)
        AddRule area, 5, RGB(255, 170, 200)
        AddRule area, 6, RGB(70, 160, 255)
        AddRule area, 7, RGB(20, 80, 190)
        AddRule area, 8, RGB(120, 190, 255)
        AddRule area, 9, RGB(165, 212, 255)
        area.NumberFormat = ";;;"
    End If
End Sub

Private Sub AddRule(area As Range, n As Long, col As Long)
    area.FormatConditions.Add(xlCellValue, xlEqual, "=" & n).Interior.Color = col
End Sub

Private Sub DrawBlobs()
    Dim pic(0 To FLOOR_Y + 1, 0 To COLS_ + 1) As Long, who(0 To FLOOR_Y + 1, 0 To COLS_ + 1) As Long
    Dim rw As Long, c As Long, b As Long, w As Long, half As Double, tall_ As Double

    For b = 1 To 2
        If alive(b) Then FillBlob b, pic, who
    Next b
    For b = 1 To 2 * BABIES
        If born(b) Then
            tall_ = bSize(b) * (1 - flat(b))
            For rw = 1 To FLOOR_Y
                If Abs(rw - 0.5 - by(b)) < tall_ Then
                    half = bSize(b) * (1 + flat(b)) * Sqr(1 - ((rw - 0.5 - by(b)) / tall_) ^ 2)
                    For c = Int(bx(b) - half + 1.5) To Int(bx(b) + half + 0.5)
                        If c >= 1 And c <= COLS_ Then pic(rw, c) = IIf(b <= BABIES, 1, 6): who(rw, c) = 2 + b
                    Next c
                End If
            Next rw
        End If
    Next b

    For rw = 1 To FLOOR_Y
        For c = 1 To COLS_
            w = who(rw, c)
            If w > 0 Then
                ' go by who it is not the colour, or two pink ones touching look like one
                If who(rw - 1, c) <> w Or who(rw + 1, c) <> w _
                    Or who(rw, c - 1) <> w Or who(rw, c + 1) <> w Then
                    pic(rw, c) = IIf(w = 1 Or (w > 2 And w <= 2 + BABIES), 2, 7)
                End If
            End If
        Next c
    Next rw
    TypeCells pic
End Sub

' go along each row. every time you cross the skin you swap between outside and inside
Private Sub FillBlob(b As Long, pic() As Long, who() As Long)
    Dim rw As Long, c As Long, i As Long, j As Long, yy As Double, fill As Long, tight As Double
    Dim inside(1 To COLS_) As Boolean, from As Long

    ' paler the more he's stretched
    fill = IIf(b = 1, 1, 6)
    tight = Stretch(b)
    If tight > 1.5 Then fill = IIf(b = 1, 4, 8)
    If tight > 2 Then fill = IIf(b = 1, 5, 9)

    For rw = 1 To FLOOR_Y
        yy = rw - 0.5
        For i = 0 To DOTS - 1
            j = nextDot(i)
            If (y(b, i) > yy) <> (y(b, j) > yy) Then
                from = Int(x(b, i) + (yy - y(b, i)) / (y(b, j) - y(b, i)) * (x(b, j) - x(b, i)) + 1.5)
                For c = from To COLS_: inside(c) = Not inside(c): Next c
            End If
        Next i
        For c = 1 To COLS_
            If inside(c) Then pic(rw, c) = fill: who(rw, c) = b: inside(c) = False
        Next c
    Next rw

    ' shiny bit, moves with his skin
    i = Nearest(b, midX(b) - 100, midY(b) - 100)
    j = Int(midY(b) + 0.6 * (y(b, i) - midY(b)))
    from = Int(midX(b) + 0.6 * (x(b, i) - midX(b)))
    For rw = j To j + 2
        For c = from To from + 3
            If rw >= 1 And rw <= FLOOR_Y And c >= 1 And c <= COLS_ Then
                If who(rw, c) = b And rw - j + c - from < 4 Then pic(rw, c) = 3
            End If
        Next c
    Next rw
End Sub

' colouring the cells was like 10 frames a second. typing numbers and letting conditional formatting do it is way faster
' only retypes the patches that changed
Private Sub TypeCells(pic() As Long)
    Dim top_ As Long, left_ As Long, right_ As Long, c As Long, i As Long, j As Long, k As Long, changed As Boolean, out_() As Variant
    For top_ = 1 To FLOOR_Y Step TALL
        left_ = 0
        ' goes one past the edge so the last patch gets typed too
        For c = 1 To COLS_ + WIDE Step WIDE
            changed = False
            If c <= COLS_ Then changed = PatchChanged(pic, top_, c)
            If changed And left_ = 0 Then left_ = c
            If Not changed And left_ > 0 Then
                right_ = c - 1: If right_ > COLS_ Then right_ = COLS_
                ReDim out_(1 To TALL, 1 To right_ - left_ + 1)
                For i = 1 To TALL
                    For j = left_ To right_
                        k = pic(top_ + i - 1, j)
                        shown(top_ + i - 1, j) = k
                        If k > 0 Then out_(i, j - left_ + 1) = k
                    Next j
                Next i
                sh.Range(sh.Cells(top_, left_), sh.Cells(top_ + TALL - 1, right_)).Value = out_
                left_ = 0
            End If
        Next c
    Next top_
End Sub

Private Function PatchChanged(pic() As Long, top_ As Long, left_ As Long) As Boolean
    Dim rw As Long, c As Long
    For rw = top_ To top_ + TALL - 1
        For c = left_ To left_ + WIDE - 1
            If c <= COLS_ Then
                If pic(rw, c) <> shown(rw, c) Then PatchChanged = True: Exit Function
            End If
        Next c
    Next rw
End Function


