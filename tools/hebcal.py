"""Civil<->Hebrew conversion (Calendrical Calculations, Rata Die). Reference impl
used to generate and validate the C++ port that runs on the device."""

HEBREW_EPOCH = -1373427  # RD of 1 Tishrei AM 1

def gregorian_leap(y): return y%4==0 and (y%100!=0 or y%400==0)

def fixed_from_gregorian(y, m, d):
    c = 0
    if m > 2: c = -1 if gregorian_leap(y) else -2
    return (365*(y-1) + (y-1)//4 - (y-1)//100 + (y-1)//400
            + (367*m-362)//12 + c + d)

def gregorian_from_fixed(rd):
    d0 = rd-1; n400,d1 = divmod(d0,146097); n100,d2 = divmod(d1,36524)
    n4,d3 = divmod(d2,1461); n1 = d3//365
    y = 400*n400+100*n100+4*n4+n1
    y = y if (n100==4 or n1==4) else y+1
    prior = rd - fixed_from_gregorian(y,1,1)
    corr = 0
    if rd >= fixed_from_gregorian(y,3,1):
        corr = 1 if gregorian_leap(y) else 2
    m = (12*(prior+corr)+373)//367
    return y, m, rd - fixed_from_gregorian(y,m,1) + 1

def hebrew_leap(y): return ((7*y+1) % 19) < 7
def last_month_of_hebrew_year(y): return 13 if hebrew_leap(y) else 12

def hebrew_elapsed_days(y):
    months = (235*y - 234)//19
    parts  = 12084 + 13753*months
    day    = 29*months + parts//25920
    return day+1 if (3*(day+1)) % 7 < 3 else day

def hebrew_year_delay(y):
    last, present, nxt = (hebrew_elapsed_days(y-1), hebrew_elapsed_days(y),
                          hebrew_elapsed_days(y+1))
    if nxt - present == 356: return 2
    if present - last == 382: return 1
    return 0

def hebrew_new_year(y):
    return HEBREW_EPOCH + hebrew_elapsed_days(y) + hebrew_year_delay(y)

def days_in_hebrew_year(y): return hebrew_new_year(y+1) - hebrew_new_year(y)

def long_cheshvan(y): return days_in_hebrew_year(y) % 10 == 5
def short_kislev(y):  return days_in_hebrew_year(y) % 10 == 3

def days_in_hebrew_month(y, m):
    if m in (2,4,6,10,13): return 29
    if m == 12 and not hebrew_leap(y): return 29
    if m == 8 and not long_cheshvan(y): return 29
    if m == 9 and short_kislev(y): return 29
    return 30

def fixed_from_hebrew(y, m, d):
    """Month numbering: 7=Tishrei ... 12=Elul (ecclesiastical, Nisan=1)."""
    rd = hebrew_new_year(y) + d - 1
    if m < 7:  # Nisan..Adar(II) -- after Tishrei in the civil year
        for mm in range(7, last_month_of_hebrew_year(y)+1):
            rd += days_in_hebrew_month(y, mm)
        for mm in range(1, m):
            rd += days_in_hebrew_month(y, mm)
    else:
        for mm in range(7, m):
            rd += days_in_hebrew_month(y, mm)
    return rd

def hebrew_from_fixed(rd):
    approx = (98496*(rd-HEBREW_EPOCH))//35975351 + 1
    y = approx-1
    while hebrew_new_year(y+1) <= rd: y += 1
    start = 7 if rd < fixed_from_hebrew(y,1,1) else 1
    m = start
    while rd > fixed_from_hebrew(y, m, days_in_hebrew_month(y,m)): m += 1
    return y, m, rd - fixed_from_hebrew(y,m,1) + 1
