#include <QtTest>
#include <QFile>
#include <QSet>
#include <cstring>
#include <new>
#include "../libircclient/channel.h"
#include "../libircclient/network.h"
#include "../libircclient/parser.h"
#include "../libirc/irc_numerics.h"
#include "../libirc/mode.h"
#include "../libirc/serveraddress.h"

class ParserTest : public QObject
{
        Q_OBJECT

    private Q_SLOTS:
        void testCasePrivmsg();
        void testCasePingWithoutPrefix();
        void testCaseIrcv3ServerTime();
        void testCaseIrcv3ServerTimeZone();
        void testCaseIrcv3MultipleTags();
        void testCaseIrcv3EscapedTagValues();
        void testCaseIrcv3InvalidTagOnlyLine();
        void testCaseServerCommunicationFixture();
        void testCaseServerAddressPreservesCaseSensitiveParts();
        void testCaseModeParameters();
        void testCaseEncoding();
        void testCaseNamesKeepUserDetails();
        void testCaseNetworkSerialization();
        void testCaseChannelTypes();
        void testCaseUnknownUserModes();
        void testCaseNickConfirmedByServer();
        void testCaseChannelMaskLists();
        void testCaseUserCopy();
};

void ParserTest::testCasePrivmsg()
{
    libircclient::Parser parser(":nick!ident@example.org PRIVMSG #grumpy :hello world");

    QVERIFY(parser.IsValid());
    QCOMPARE(parser.GetNumeric(), IRC_NUMERIC_RAW_PRIVMSG);
    QCOMPARE(parser.GetSourceInfo(), QString("nick!ident@example.org"));
    QVERIFY(parser.GetSourceUserInfo() != nullptr);
    QCOMPARE(parser.GetSourceUserInfo()->GetNick(), QString("nick"));
    QCOMPARE(parser.GetSourceUserInfo()->GetIdent(), QString("ident"));
    QCOMPARE(parser.GetSourceUserInfo()->GetHost(), QString("example.org"));
    QCOMPARE(parser.GetParameters(), QList<QString>() << "#grumpy");
    QCOMPARE(parser.GetText(), QString("hello world"));
    QCOMPARE(parser.GetRaw(), QString(":nick!ident@example.org PRIVMSG #grumpy :hello world"));
    QCOMPARE(parser.GetOriginalRaw(), QString(":nick!ident@example.org PRIVMSG #grumpy :hello world"));
}

void ParserTest::testCasePingWithoutPrefix()
{
    libircclient::Parser parser("PING :server.example.org");

    QVERIFY(parser.IsValid());
    QCOMPARE(parser.GetNumeric(), IRC_NUMERIC_RAW_PING);
    QCOMPARE(parser.GetParameterLine(), QString("server.example.org"));
    QCOMPARE(parser.GetParameters(), QList<QString>() << "server.example.org");
}

void ParserTest::testCaseIrcv3ServerTime()
{
    libircclient::Parser parser("@time=2011-10-19T16:40:51.620Z :Angel!angel@example.org PRIVMSG Wiz :Hello");

    QVERIFY(parser.IsValid());
    QCOMPARE(parser.GetNumeric(), IRC_NUMERIC_RAW_PRIVMSG);
    QCOMPARE(parser.GetRaw(), QString(":Angel!angel@example.org PRIVMSG Wiz :Hello"));
    QCOMPARE(parser.GetOriginalRaw(), QString("@time=2011-10-19T16:40:51.620Z :Angel!angel@example.org PRIVMSG Wiz :Hello"));
    QCOMPARE(parser.GetTag("time"), QString("2011-10-19T16:40:51.620Z"));
    QVERIFY(parser.GetTimestamp().isValid());
    QCOMPARE(parser.GetTimestamp().date(), QDate(2011, 10, 19));
    QCOMPARE(parser.GetTimestamp().time().hour(), 16);
    QCOMPARE(parser.GetTimestamp().time().minute(), 40);
    QCOMPARE(parser.GetTimestamp().time().second(), 51);
    QCOMPARE(parser.GetTimestamp().time().msec(), 620);
}

void ParserTest::testCaseIrcv3ServerTimeZone()
{
    const QDateTime expected(QDate(2011, 10, 19), QTime(16, 40, 51), Qt::UTC);

    // Server time is in UTC, no matter what is the local time zone
    foreach (const QString &time, QStringList() << "2011-10-19T16:40:51.000Z" << "2011-10-19T16:40:51Z"
                                                << "2011-10-19T16:40:51.000" << "2011-10-19T18:40:51.000+02:00")
    {
        libircclient::Parser parser("@msgid=abc;time=" + time + " :nick!u@h PRIVMSG #grumpy :test");
        QVERIFY2(parser.HasServerTime(), qPrintable(time));
        QVERIFY2(parser.GetTimestamp() == expected, qPrintable(time));
    }

    // Messages without a valid time get the current one
    foreach (const QString &prefix, QStringList() << "" << "@msgid=abc " << "@time=nonsense " << "@time= ")
    {
        libircclient::Parser parser(prefix + ":nick!u@h PRIVMSG #grumpy :test");
        QVERIFY2(!parser.HasServerTime(), qPrintable(prefix));
        QVERIFY2(qAbs(parser.GetTimestamp().secsTo(QDateTime::currentDateTime())) < 60, qPrintable(prefix));
    }
}

void ParserTest::testCaseIrcv3MultipleTags()
{
    libircclient::Parser parser("@account=alice;away;example.com/key=value :nick!u@h JOIN #grumpy :Alice Doe");

    QVERIFY(parser.IsValid());
    QCOMPARE(parser.GetNumeric(), IRC_NUMERIC_RAW_JOIN);
    QCOMPARE(parser.GetTag("account"), QString("alice"));
    QCOMPARE(parser.GetTag("away"), QString(""));
    QCOMPARE(parser.GetTag("example.com/key"), QString("value"));
    QCOMPARE(parser.GetParameters(), QList<QString>() << "#grumpy");
    QCOMPARE(parser.GetText(), QString("Alice Doe"));
}

void ParserTest::testCaseIrcv3EscapedTagValues()
{
    libircclient::Parser parser("@label=hello\\sworld\\:\\\\ :nick!u@h NOTICE #grumpy :test");

    QVERIFY(parser.IsValid());
    QCOMPARE(parser.GetNumeric(), IRC_NUMERIC_RAW_NOTICE);
    QCOMPARE(parser.GetTag("label"), QString("hello world;\\"));
}

void ParserTest::testCaseIrcv3InvalidTagOnlyLine()
{
    libircclient::Parser parser("@time=2011-10-19T16:40:51.620Z");

    QVERIFY(!parser.IsValid());
    QCOMPARE(parser.GetOriginalRaw(), QString("@time=2011-10-19T16:40:51.620Z"));
}

void ParserTest::testCaseServerCommunicationFixture()
{
    QFile fixture(":/fixtures/fixtures/tm_irc_login.txt");
    QVERIFY2(fixture.open(QIODevice::ReadOnly), "fixture must be embedded");

    const QString input = QString::fromUtf8(fixture.readAll());
    const QStringList lines = input.split('\n');
    int inbound_count = 0;
    int outbound_count = 0;
    int valid_inbound_count = 0;
    int invalid_inbound_count = 0;
    int tagged_count = 0;
    QHash<int, int> numeric_counts;
    QSet<QString> supported_caps;
    QSet<QString> acked_caps;
    bool saw_ping = false;
    bool saw_cap_ls = false;
    bool saw_cap_ack = false;
    bool saw_welcome = false;
    bool saw_myinfo = false;
    bool saw_isupport_prefix = false;
    bool saw_isupport_chanmodes = false;
    bool saw_displayed_host = false;
    bool saw_user_mode = false;
    bool saw_extended_join = false;
    bool saw_channel_mode = false;
    bool saw_names = false;
    bool saw_end_of_names = false;
    bool saw_mode_info = false;
    bool saw_creation_time = false;
    bool saw_end_of_bans = false;

    foreach (QString line, lines)
    {
        line = line.trimmed();
        if (line.isEmpty())
            continue;

        QVERIFY2(line.contains('|'), qPrintable("fixture line missing direction: " + line));
        const QString direction = line.mid(0, line.indexOf('|'));
        const QString raw = line.mid(line.indexOf('|') + 1);

        if (direction == "out")
        {
            outbound_count++;
            continue;
        }

        QCOMPARE(direction, QString("in"));
        inbound_count++;

        libircclient::Parser parser(raw);
        if (!parser.IsValid())
        {
            invalid_inbound_count++;
            continue;
        }

        valid_inbound_count++;
        numeric_counts[parser.GetNumeric()]++;

        if (!parser.GetTags().isEmpty())
            tagged_count++;

        switch (parser.GetNumeric())
        {
            case IRC_NUMERIC_RAW_PING:
                saw_ping = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "6071ADAB");
                break;
            case IRC_NUMERIC_RAW_CAP:
                if (parser.GetParameters().size() >= 2 && parser.GetParameters()[1] == "LS")
                {
                    saw_cap_ls = true;
                    foreach (QString cap, parser.GetText().split(' ', Qt::SkipEmptyParts))
                        supported_caps.insert(cap);
                }
                if (parser.GetParameters().size() >= 2 && parser.GetParameters()[1] == "ACK")
                {
                    saw_cap_ack = true;
                    foreach (QString cap, parser.GetText().split(' ', Qt::SkipEmptyParts))
                        acked_caps.insert(cap);
                }
                break;
            case IRC_NUMERIC_WELCOME:
                saw_welcome = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "TestUser");
                QVERIFY(parser.GetText().contains("TestUser!tester@example-host.invalid"));
                break;
            case IRC_NUMERIC_MYINFO:
                saw_myinfo = true;
                QVERIFY(parser.GetParameters().contains("UnrealIRCd-6.1.9.1"));
                break;
            case IRC_NUMERIC_ISUPPORT:
                saw_isupport_prefix = saw_isupport_prefix || parser.GetParameters().contains("PREFIX=(qaohv)~&@%+");
                saw_isupport_chanmodes = saw_isupport_chanmodes || parser.GetParameters().filter("CHANMODES=").size() == 1;
                break;
            case 396:
                saw_displayed_host = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "TestUser" << "hidden-host.example.net");
                break;
            case IRC_NUMERIC_RAW_MODE:
                if (parser.GetParameters().size() >= 1 && parser.GetParameters()[0] == "TestUser")
                {
                    saw_user_mode = true;
                    QCOMPARE(parser.GetText(), QString("+iwxz"));
                }
                if (parser.GetParameters().size() >= 2 && parser.GetParameters()[0] == "#testchannel")
                {
                    saw_channel_mode = true;
                    QCOMPARE(parser.GetParameters()[1], QString("+nt"));
                    QCOMPARE(parser.GetTag("time"), QString("2026-08-08T17:05:47.771Z"));
                }
                break;
            case IRC_NUMERIC_RAW_JOIN:
                saw_extended_join = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "#testchannel" << "*");
                QCOMPARE(parser.GetText(), QString("Test User"));
                QCOMPARE(parser.GetTag("time"), QString("2026-08-08T17:05:47.771Z"));
                QVERIFY(parser.GetTimestamp().isValid());
                QCOMPARE(parser.GetTimestamp().date(), QDate(2026, 8, 8));
                break;
            case IRC_NUMERIC_NAMREPLY:
                saw_names = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "TestUser" << "=" << "#testchannel");
                QCOMPARE(parser.GetText(), QString("@TestUser"));
                break;
            case IRC_NUMERIC_ENDOFNAMES:
                saw_end_of_names = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "TestUser" << "#testchannel");
                break;
            case IRC_NUMERIC_MODEINFO:
                saw_mode_info = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "TestUser" << "#testchannel" << "+nt");
                break;
            case IRC_NUMERIC_CREATIONTIME:
                saw_creation_time = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "TestUser" << "#testchannel" << "1786208747");
                break;
            case IRC_NUMERIC_ENDOFBANS:
                saw_end_of_bans = true;
                QCOMPARE(parser.GetParameters(), QList<QString>() << "TestUser" << "#testchannel");
                break;
        }
    }

    QCOMPARE(outbound_count, 9);
    QCOMPARE(inbound_count, 36);
    QCOMPARE(valid_inbound_count, inbound_count);
    QCOMPARE(invalid_inbound_count, 0);
    QCOMPARE(tagged_count, 2);
    QVERIFY(saw_ping);
    QVERIFY(saw_cap_ls);
    QVERIFY(saw_cap_ack);
    QVERIFY(saw_welcome);
    QVERIFY(saw_myinfo);
    QVERIFY(saw_isupport_prefix);
    QVERIFY(saw_isupport_chanmodes);
    QVERIFY(saw_displayed_host);
    QVERIFY(saw_user_mode);
    QVERIFY(saw_extended_join);
    QVERIFY(saw_channel_mode);
    QVERIFY(saw_names);
    QVERIFY(saw_end_of_names);
    QVERIFY(saw_mode_info);
    QVERIFY(saw_creation_time);
    QVERIFY(saw_end_of_bans);
    QVERIFY(supported_caps.contains("away-notify"));
    QVERIFY(supported_caps.contains("extended-join"));
    QVERIFY(supported_caps.contains("multi-prefix"));
    QVERIFY(supported_caps.contains("chghost"));
    QVERIFY(supported_caps.contains("server-time"));
    QCOMPARE(acked_caps, QSet<QString>() << "away-notify" << "extended-join" << "multi-prefix" << "chghost" << "server-time");
    QCOMPARE(numeric_counts.value(IRC_NUMERIC_MOTD), 5);
    QCOMPARE(numeric_counts.value(IRC_NUMERIC_ISUPPORT), 4);
}

void ParserTest::testCaseServerAddressPreservesCaseSensitiveParts()
{
    libirc::ServerAddress address("IRCS://CaseNick~CaseIdent:CasePASS@IRC.EXAMPLE.NET:6697/#MixedCase,ChanKey");

    QVERIFY(address.IsValid());
    QVERIFY(address.UsingSSL());
    QCOMPARE(address.GetHost(), QString("irc.example.net"));
    QCOMPARE(address.GetPort(), 6697u);
    QCOMPARE(address.GetNick(), QString("CaseNick"));
    QCOMPARE(address.GetIdent(), QString("CaseIdent"));
    QCOMPARE(address.GetPassword(), QString("CasePASS"));
    QCOMPARE(address.GetSuffix(), QString("#MixedCase,ChanKey"));
}

static QString modesToString(const QString &mode, const QStringList &parameters)
{
    // CHANMODES=beI,kfL,lj,... PREFIX=(ov)@+
    const QList<char> always = QList<char>() << 'o' << 'v' << 'b' << 'k';
    const QList<char> when_set = QList<char>() << 'l' << 'j';
    QStringList result;
    foreach (libirc::SingleMode sm, libirc::SingleMode::ToModeList(mode, parameters, always, when_set))
        result << QString(sm.IsIncluding() ? "+" : "-") + QChar(sm.Get()) + "=" + sm.Parameter;
    return result.join(" ");
}

void ParserTest::testCaseModeParameters()
{
    // Type C modes have a parameter only when they are being set
    QCOMPARE(modesToString("+lo", QStringList() << "50" << "nick"), QString("+l=50 +o=nick"));
    QCOMPARE(modesToString("-l+o", QStringList() << "nick"), QString("-l= +o=nick"));
    QCOMPARE(modesToString("-lo", QStringList() << "nick"), QString("-l= -o=nick"));
    QCOMPARE(modesToString("+jl-l+v", QStringList() << "5:10" << "50" << "nick"), QString("+j=5:10 +l=50 -l= +v=nick"));
    // Other modes have it always or never
    QCOMPARE(modesToString("+kn-k+b", QStringList() << "key" << "key" << "*!*@host"), QString("+k=key +n= -k=key +b=*!*@host"));
    // Nothing is made up when the parameter is missing
    QCOMPARE(modesToString("+ol", QStringList() << "nick"), QString("+o=nick"));
}

void ParserTest::testCaseEncoding()
{
    libirc::ServerAddress address("irc.example.net", false, 6667, "nick");
    const QString text = QString::fromUtf8("caf\xc3\xa9 \xe2\x82\xac");

    foreach (libircclient::Encoding encoding, QList<libircclient::Encoding>() << libircclient::EncodingDefault << libircclient::EncodingUTF8)
    {
        libircclient::Network network(address, "test", encoding);
        QCOMPARE(network.EncodeText(text), text.toUtf8());
        QCOMPARE(network.DecodeText(network.EncodeText(text)), text);
    }
    foreach (libircclient::Encoding encoding, QList<libircclient::Encoding>() << libircclient::EncodingASCII << libircclient::EncodingLatin)
    {
        libircclient::Network network(address, "test", encoding);
        QCOMPARE(network.EncodeText(text), QByteArray("caf\xe9 ?"));
        QCOMPARE(network.DecodeText(network.EncodeText(text)), text.left(5) + "?");
    }
    // Stored values, 3 was UTF-16, which can't be used in IRC protocol
    foreach (int value, QList<int>() << 0 << 1 << 2 << 5)
        QCOMPARE(static_cast<int>(libircclient::Network::EncodingFromInt(value)), value);
    foreach (int value, QList<int>() << -1 << 3 << 4 << 6)
        QCOMPARE(libircclient::Network::EncodingFromInt(value), libircclient::EncodingDefault);
    libircclient::Network original(address, "test");
    QHash<QString, QVariant> hash = original.ToHash();
    hash["encoding"] = 3;
    libircclient::Network loaded(hash);
    QCOMPARE(loaded.GetEncoding(), libircclient::EncodingDefault);
}

class OfflineNetwork : public libircclient::Network
{
    public:
        OfflineNetwork(libirc::ServerAddress &server) : libircclient::Network(server, "test") {}
        // Process a line as if it was received from server
        void Receive(const QByteArray &line) { this->OnReceive(line); }
};

void ParserTest::testCaseNamesKeepUserDetails()
{
    libirc::ServerAddress address("irc.example.net", false, 6667, "me");
    OfflineNetwork network(address);

    network.Receive(":me!u@h JOIN #grumpy");
    network.Receive(":srv 353 me = #grumpy :me @alice bob");
    network.Receive(":srv 352 me #grumpy ident host.example.org srv.example.org alice G@ :1 Alice Doe");
    network.Receive(":srv 353 me = #grumpy :me +Alice @bob carol");

    libircclient::Channel *channel = network.GetChannel("#grumpy");
    QVERIFY(channel != nullptr);
    QCOMPARE(channel->GetUserCount(), 4);
    libircclient::User *alice = channel->GetUser("alice");
    QVERIFY(alice != nullptr);
    // Details from WHO are kept
    QCOMPARE(alice->GetIdent(), QString("ident"));
    QCOMPARE(alice->GetHost(), QString("host.example.org"));
    QCOMPARE(alice->GetRealname(), QString("Alice Doe"));
    QCOMPARE(alice->ServerName, QString("srv.example.org"));
    QVERIFY(alice->IsAway);
    // Modes are updated
    QCOMPARE(alice->GetPrefixedNick(), QString("+alice"));
    QCOMPARE(alice->GetHighestCUMode(), 'v');
    QCOMPARE(channel->GetUser("bob")->GetPrefixedNick(), QString("@bob"));
    QVERIFY(channel->GetUser("carol") != nullptr);
}

void ParserTest::testCaseNetworkSerialization()
{
    // Use a memory full of garbage, so that members without initial value can be found
    void *memory = ::operator new(sizeof(libircclient::Network));
    memset(memory, 0xff, sizeof(libircclient::Network));
    libircclient::Network *empty = new (memory) libircclient::Network(QHash<QString, QVariant>());
    QCOMPARE(empty->IsSSL(), false);
    QCOMPARE(empty->GetPort(), 0u);
    QCOMPARE(empty->ToHash()["autoIdentify"].toBool(), false);
    empty->~Network();
    ::operator delete(memory);

    foreach (bool ssl, QList<bool>() << true << false)
    {
        libirc::ServerAddress address("irc.example.net", ssl, 6697, "nick");
        libircclient::Network original(address, "test");
        libircclient::Network loaded(original.ToHash());
        QCOMPARE(loaded.IsSSL(), ssl);
        QCOMPARE(loaded.GetPort(), 6697u);
    }
}

void ParserTest::testCaseChannelTypes()
{
    libirc::ServerAddress address("irc.example.net", false, 6667, "me");
    OfflineNetwork network(address);

    // Default
    QVERIFY(network.IsChannel("#grumpy"));
    QVERIFY(network.IsChannel("&grumpy"));
    QVERIFY(!network.IsChannel("+grumpy"));
    QVERIFY(!network.IsChannel("grumpy"));
    QVERIFY(!network.IsChannel(""));

    network.Receive(":srv 005 me CHANTYPES=#+! PREFIX=(ov)@+ :are supported by this server");
    QVERIFY(network.IsChannel("+grumpy"));
    QVERIFY(network.IsChannel("!ABCDEgrumpy"));
    QVERIFY(!network.IsChannel("&grumpy"));

    // Everything has to work in these channels
    network.Receive(":me!u@h JOIN +grumpy");
    network.Receive(":srv 353 me = +grumpy :me bob");
    network.Receive(":srv 352 me +grumpy ident host.example.org srv.example.org bob H :0 Bob");
    network.Receive(":bob!ident@host.example.org MODE +grumpy +o bob");
    libircclient::Channel *channel = network.GetChannel("+grumpy");
    QVERIFY(channel != nullptr);
    QCOMPARE(channel->GetUser("bob")->GetHost(), QString("host.example.org"));
    QCOMPARE(channel->GetUser("bob")->GetPrefixedNick(), QString("@bob"));

    libircclient::Network loaded(network.ToHash());
    QCOMPARE(loaded.GetChannelPrefixes(), QList<char>() << '#' << '+' << '!');

    // Networks without channels
    network.Receive(":srv 005 me CHANTYPES= :are supported by this server");
    QVERIFY(!network.IsChannel("#grumpy"));
}

void ParserTest::testCaseUnknownUserModes()
{
    libirc::ServerAddress address("irc.example.net", false, 6667, "me");
    OfflineNetwork network(address);

    // Duplicates and modes that are not in PREFIX are removed
    network.Receive(":srv 005 me PREFIX=(ohv)@%+ :are supported by this server");
    QCOMPARE(network.ModeHelper_GetSortedCUModes(QList<char>() << 'v' << 'x' << 'o' << 'v'), QList<char>() << 'o' << 'v');
    QCOMPARE(network.ModeHelper_GetSortedChannelPrefixes(QList<char>() << '+' << '!' << '@' << '+'), QList<char>() << '@' << '+');
    QVERIFY(network.ModeHelper_GetSortedCUModes(QList<char>() << 'x').isEmpty());

    // Server changed the list of modes while bob had one that is not there anymore
    network.Receive(":me!u@h JOIN #grumpy");
    network.Receive(":srv 353 me = #grumpy :me @bob");
    network.Receive(":srv 005 me PREFIX=(hv)%+ :are supported by this server");
    network.Receive(":srv MODE #grumpy +h bob");
    network.Receive(":srv MODE #grumpy +v bob");
    libircclient::User *bob = network.GetChannel("#grumpy")->GetUser("bob");
    QCOMPARE(bob->CUModes, QList<char>() << 'h' << 'v');
    QCOMPARE(bob->ChannelPrefixes, QList<char>() << '%' << '+');
}

void ParserTest::testCaseNickConfirmedByServer()
{
    libirc::ServerAddress address("irc.example.net", false, 6667, "averylongnick");

    // Server truncated the nick
    OfflineNetwork network(address);
    network.Receive(":srv 001 averylong :Welcome");
    QCOMPARE(network.GetNick(), QString("averylong"));
    network.Receive(":averylong!u@h JOIN #grumpy");
    QVERIFY(network.GetChannel("#grumpy") != nullptr);
    // This is someone else
    network.Receive(":averylongnick!u@h JOIN #other");
    QVERIFY(network.GetChannel("#other") == nullptr);

    // Reply without a nick is ignored
    OfflineNetwork no_nick(address);
    no_nick.Receive(":srv 001 :Welcome");
    QCOMPARE(no_nick.GetNick(), QString("averylongnick"));
    no_nick.Receive(":srv 001");
    QCOMPARE(no_nick.GetNick(), QString("averylongnick"));
}

void ParserTest::testCaseChannelMaskLists()
{
    libirc::ServerAddress address("irc.example.net", false, 6667, "me");
    OfflineNetwork network(address);
    QStringList events;
    QObject::connect(&network, &libircclient::Network::Event_CPMInserted, [&](libircclient::Parser*, libircclient::ChannelPMode mode, libircclient::Channel *channel) {
        events << QString(QChar(mode.Get())) + " " + channel->GetName() + " " + mode.Parameter + " " + mode.SetBy.GetNick() + " " +
                  (mode.SetOn.isValid() ? QString::number(mode.SetOn.toMSecsSinceEpoch() / 1000) : QString("-"));
    });
    QObject::connect(&network, &libircclient::Network::Event_PMode, [&](libircclient::Parser*, char mode) { events << QString("item ") + QChar(mode); });
    QObject::connect(&network, &libircclient::Network::Event_EndOfBans, [&](libircclient::Parser*) { events << "end b"; });
    QObject::connect(&network, &libircclient::Network::Event_EndOfExcepts, [&](libircclient::Parser*) { events << "end e"; });
    QObject::connect(&network, &libircclient::Network::Event_EndOfInvites, [&](libircclient::Parser*) { events << "end I"; });
    QObject::connect(&network, &libircclient::Network::Event_Unknown, [&](libircclient::Parser *parser) { events << "unknown " + parser->GetRaw(); });
    QObject::connect(&network, &libircclient::Network::Event_Broken, [&](libircclient::Parser*, QString reason) { events << "broken " + reason; });

    network.Receive(":me!u@h JOIN #grumpy");
    events.clear();
    network.Receive(":srv 367 me #grumpy *!*@ban op!u@h 1448444377");
    network.Receive(":srv 368 me #grumpy :End of Channel Ban List");
    network.Receive(":srv 348 me #grumpy *!*@except op!u@h 1448444378");
    network.Receive(":srv 349 me #grumpy :End of Channel Exception List");
    network.Receive(":srv 346 me #grumpy *!*@invite op!u@h 1448444379");
    network.Receive(":srv 347 me #grumpy :End of Channel Invite List");
    QCOMPARE(events, QStringList() << "b #grumpy *!*@ban op 1448444377" << "item b" << "end b"
                                   << "e #grumpy *!*@except op 1448444378" << "item e" << "end e"
                                   << "I #grumpy *!*@invite op 1448444379" << "item I" << "end I");
    // Invites are not mixed with others
    QCOMPARE(network.GetChannel("#grumpy")->GetBans().count(), 1);
    QCOMPARE(network.GetChannel("#grumpy")->GetExceptions().count(), 1);

    // Some servers send only the mask
    events.clear();
    network.Receive(":srv 346 me #grumpy *!*@short");
    network.Receive(":srv 367 me #grumpy *!*@short op");
    network.Receive(":srv 346 me #grumpy");
    QCOMPARE(events, QStringList() << "I #grumpy *!*@short  -" << "item I" << "b #grumpy *!*@short op -" << "item b" << "broken Invalid PMODE");
}

void ParserTest::testCaseUserCopy()
{
    libircclient::User user("nick!ident@host");
    user.SetRealname("Real Name");
    user.IsAway = true;
    user.AwayMs = "lunch";
    user.ServerName = "srv.example.org";
    user.Hops = 2;
    user.CUModes << 'o';
    user.ChannelPrefixes << '@';

    libircclient::Channel channel("#grumpy", nullptr);
    channel.InsertUser(new libircclient::User(&user));
    // Copy of a channel makes a copy of its users as well
    libircclient::Channel copy(&channel);
    libircclient::User *result = copy.GetUser("nick");
    QVERIFY(result != nullptr);
    QVERIFY(result != channel.GetUser("nick"));
    QCOMPARE(result->ToString(), user.ToString());
    QCOMPARE(result->GetRealname(), QString("Real Name"));
    QCOMPARE(result->IsAway, true);
    QCOMPARE(result->AwayMs, QString("lunch"));
    QCOMPARE(result->ServerName, QString("srv.example.org"));
    QCOMPARE(result->Hops, 2);
    QCOMPARE(result->CUModes, QList<char>() << 'o');
    QCOMPARE(result->ChannelPrefixes, QList<char>() << '@');
}

QTEST_APPLESS_MAIN(ParserTest)

#include "parser_ut.moc"
